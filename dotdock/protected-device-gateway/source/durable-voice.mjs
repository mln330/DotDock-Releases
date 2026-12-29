// Isolated renewable voice grant lifecycle. Does not add public routes, owner
// capabilities, provider callbacks or account access. Existing PCM encryption
// remains byte compatible. A real trusted worker must authorize each claim.
import {openKeys} from './durable-d1.mjs';
const E=new TextEncoder();
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const rnd=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const must=v=>{if(!v)throw Error('denied')};
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const time=n=>Number.isSafeInteger(n)&&n>0;
const safeEq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let v=0;for(let i=0;i<64;i++)v|=a.charCodeAt(i)^b.charCodeAt(i);return v===0};
const lease="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')";
const args=r=>[r.box,r.owner,r.revision];
// Database time, evaluated at the actual atomic statement, not HTTP ingress.
export const dbNow="(CAST(strftime('%s','now') AS INTEGER)*1000+CAST(substr(strftime('%f','now'),4,3) AS INTEGER))";
export const readyDeadline=e=>`(${e}.prewake=0 OR (${e}.ready_at>0 AND (${e}.wait_started=0 OR ${e}.ready_at<${e}.wait_started+24000)))`;
const prewakeUploadGuard=`NOT EXISTS(SELECT 1 FROM durable_event_outbox e WHERE e.request_id=durable_voice.request_id AND e.prewake=1 AND
 (e.state NOT IN ('dispatching','delivered') OR e.expires<=${dbNow} OR (e.wait_started>0 AND ${dbNow}>=e.wait_started+24000)
 OR NOT EXISTS(SELECT 1 FROM durable_event_subscription s WHERE s.box=e.box AND s.owner=e.owner AND s.revision=e.revision AND s.subscription_id=e.subscription_id AND s.state='armed' AND s.expires>${dbNow})))`;
const eventClaimGuard=`EXISTS(SELECT 1 FROM durable_event_outbox e JOIN durable_event_subscription s ON s.box=e.box AND s.owner=e.owner AND s.revision=e.revision
 WHERE e.request_id=durable_voice.request_id AND e.box=durable_voice.box AND e.owner=durable_voice.owner AND e.revision=durable_voice.revision
 AND e.state IN ('dispatching','delivered') AND e.expires>${dbNow} AND s.state='armed' AND s.expires>${dbNow}
 AND (e.prewake=0 OR e.subscription_id=s.subscription_id) AND ${readyDeadline('e')})`;
const activeStates="('requested','offered','uploading','uploaded','claimed')";
export const voiceText=(origin,owner,box,ts,nonce)=>['dotdock/durable/voice/request/v1',origin,owner,box,ts,nonce].join('\n');
export const intentText=(origin,owner,box,ts,nonce)=>['dotdock/durable/voice/intent/v1',origin,owner,box,ts,nonce].join('\n');
export const intentTextV2=(origin,owner,box,ts,nonce)=>['dotdock/durable/voice/intent/v2',origin,owner,box,ts,nonce].join('\n');
export const workerWaitText=(origin,box,request,ts,nonce)=>['dotdock/durable/worker/wait/v1',origin,box,request,ts,nonce].join('\n');
export const claimText=(origin,r,ts,nonce)=>['dotdock/durable/voice/claim/v1',origin,r.scope,r.owner,r.box,r.request_id,r.grant_id,r.expires,ts,nonce].join('\n');
async function mac(key,txt){must(hex(key,64));const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(txt)))}
export class DurableVoice{
 constructor(db,wrap,origin,worker){must(hex(wrap,64)&&/^https:\/\/[a-z0-9.-]+$/.test(origin)&&worker&&hex(worker.keyId,32)&&hex(worker.key,64)&&hex(worker.recipient,130)&&worker.recipient.startsWith('04'));this.db=db;this.wrap=wrap;this.origin=origin;this.worker=worker;}
 async row(id,now,field='request_id'){must(hex(id,32)&&['request_id','grant_id'].includes(field));const r=await this.db.prepare(`SELECT * FROM durable_voice WHERE ${field}=? AND expires>?`).bind(id,now).first();must(r);return r}
 async expireDue(){
  // DB time is the authority. Only existing authenticated activity invokes
  // this cleanup; no idle model wake or extra external service.
  await this.db.prepare(`UPDATE durable_voice SET state='revoked',epk='',iv='',length=0,cipher='' WHERE state IN ${activeStates} AND (expires<=${dbNow} OR EXISTS(SELECT 1 FROM durable_voice_reply r WHERE r.request_id=durable_voice.request_id AND r.expires<=${dbNow}))`).bind().run();
 }
 async cleanup(now){
  // No automatic re-recording: expire grants, delete ciphertext, retain bounded tombstone.
  await this.expireDue();
  await this.db.prepare("DELETE FROM durable_voice WHERE expires<? AND state IN ('complete','revoked')").bind(now-86400000).run();
 }
 async request(a,now=Date.now(),fixedProbe=false,prewake=false,intent=false,longIntent=false){
  must(!longIntent||intent&&!fixedProbe);
  must(!fixedProbe||!prewake);
  must(exact(a,['box','ts','nonce','proof'])&&hex(a.box,32)&&hex(a.nonce,32)&&time(a.ts)&&time(now)&&Math.abs(a.ts-now)<=30000);
  const l=await this.db.prepare("SELECT * FROM durable_link WHERE box=? AND phase='active'").bind(a.box).first();must(l);
  const k=await openKeys(l,this.wrap);must(safeEq(a.proof,await mac(k.reader,(longIntent?intentTextV2:(prewake||intent)?intentText:voiceText)(this.origin,l.owner,l.box,a.ts,a.nonce))));
  await this.cleanup(now);
  const req=rnd(),grant=rnd(),scope=rnd(),receipt=rnd(),expires=now+(longIntent?300000:120000);
  const armedGuard=prewake?` AND EXISTS(SELECT 1 FROM durable_event_subscription s WHERE s.box=? AND s.owner=? AND s.revision=? AND s.state='armed' AND s.expires>${dbNow})`:"";
  const probeGuard=fixedProbe?" AND EXISTS(SELECT 1 FROM durable_voice_probe p WHERE p.box=? AND p.owner=? AND p.revision=? AND p.request_id='' AND p.expires>?)":"";
  const res=await this.db.batch([
   this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(a.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${lease}`).bind(a.box,a.nonce,Math.max(now,a.ts)+60000,receipt,l.box,l.box,l.owner,l.revision),
   this.db.prepare(`INSERT INTO durable_voice(request_id,box,owner,revision,scope,grant_id,recipient,worker_key_id,issued,expires,state) SELECT ?,?,?,?,?,?,?,?,?,?,'requested' WHERE ${lease} AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?) AND NOT EXISTS(SELECT 1 FROM durable_voice WHERE box=? AND expires>? AND state IN ${activeStates})${probeGuard}${armedGuard}`).bind(req,l.box,l.owner,l.revision,scope,grant,this.worker.recipient,this.worker.keyId,now,expires,l.box,l.owner,l.revision,l.box,a.nonce,receipt,l.box,now,...(fixedProbe?[l.box,l.owner,l.revision,now]:[]),...(prewake?[l.box,l.owner,l.revision]:[])),
   ...(prewake?[this.db.prepare(`INSERT INTO durable_event_outbox(request_id,box,owner,revision,event_id,expires,state,prewake,subscription_id)
    SELECT v.request_id,v.box,v.owner,v.revision,'evt_'||v.request_id,MIN(v.expires,s.expires),'queued',1,s.subscription_id
    FROM durable_voice v JOIN durable_event_subscription s ON s.box=v.box AND s.owner=v.owner AND s.revision=v.revision
    WHERE v.request_id=? AND v.state='requested' AND s.state='armed' AND s.expires>v.issued AND ${lease}`).bind(req,l.box,l.owner,l.revision)]:[]),
   ...(fixedProbe?[this.db.prepare("UPDATE durable_voice_probe SET request_id=?,expires=? WHERE box=? AND owner=? AND revision=? AND request_id='' AND expires>? AND EXISTS(SELECT 1 FROM durable_voice WHERE request_id=? AND box=? AND owner=? AND state='requested')").bind(req,expires,l.box,l.owner,l.revision,now,req,l.box,l.owner)]:[])
  ]);
  if(prewake&&res[2].meta.changes===1&&res[3].meta.changes!==1){await this.cancel(l.owner,req);throw Error('denied')}
  must(res[1].meta.changes===1&&res[2].meta.changes===1&&(!(fixedProbe||prewake)||res[3].meta.changes===1));return {state:'requested',request_id:req,expires};
 }
 // The owner is passed from verified HTTPS Site identity; the UI makes this
 // call only after the OS microphone-permission gesture, not on page load.
 async offer(owner,request,now=Date.now()){
  must(hex(owner,64));const r=await this.row(request,now);must(r.owner===owner&&r.worker_key_id===this.worker.keyId);
  const u=await this.db.prepare(`UPDATE durable_voice SET state='offered' WHERE request_id=? AND owner=? AND expires>? AND state='requested' AND expires>${dbNow} AND ${lease}`).bind(request,owner,now,...args(r)).run();must(u.meta.changes===1);
  return {origin:this.origin,scope:r.scope,owner:r.owner,box:r.box,grant:r.grant_id,expires:r.expires,recipient:r.recipient};
 }
 // Bounded adapter receives already length-checked byte buffer; actual HTTP
 // route MUST reserve before streaming body, maintain deadline and explicit auth.
 async reserve(owner,meta,now=Date.now()){
  must(hex(owner,64)&&exact(meta,['grant','epk','iv','length'])&&hex(meta.grant,32)&&hex(meta.epk,130)&&meta.epk.startsWith('04')&&hex(meta.iv,24)&&Number.isSafeInteger(meta.length)&&meta.length>=3244&&meta.length<=320044&&meta.length%2===0);
  const r=await this.row(meta.grant,now,'grant_id');must(r.owner===owner);
  const u=await this.db.prepare(`UPDATE durable_voice SET state='uploading',epk=?,iv=?,length=? WHERE grant_id=? AND owner=? AND expires>? AND state='offered' AND expires>${dbNow} AND ${prewakeUploadGuard} AND ${lease}`).bind(meta.epk,meta.iv,meta.length,r.grant_id,owner,now,...args(r)).run();must(u.meta.changes===1);return {grant_id:r.grant_id,request_id:r.request_id};
 }
 async upload(owner,grant,body,now=Date.now()){
  const r=await this.row(grant,now,'grant_id');must(owner===r.owner&&r.state==='uploading'&&body instanceof Uint8Array&&body.length===r.length+16);
  /* D1 meta.changes counts trigger writes (the event outbox row). Check the exact CAS result, never cumulative changes. */
  const u=await this.db.prepare(`UPDATE durable_voice SET state='uploaded',cipher=? WHERE grant_id=? AND owner=? AND expires>? AND state='uploading' AND expires>${dbNow} AND ${prewakeUploadGuard} AND ${lease} RETURNING request_id`).bind(hx(body),grant,owner,now,...args(r)).first();must(u?.request_id===r.request_id);return {request_id:r.request_id};
 }
 // Same one-use event scope, exact IDs and trusted worker HMAC. Never returns
 // a transcript, capture, grant key or another session. No daemon.
 async workerWait(a,events,signal,now=Date.now(),windowMs=8000){
  must(exact(a,['box','request_id','ts','nonce','proof'])&&hex(a.box,32)&&hex(a.request_id,32)&&hex(a.nonce,32)&&time(a.ts)&&Math.abs(a.ts-now)<=30000&&windowMs>0&&windowMs<=8000);
  must(safeEq(a.proof,await mac(this.worker.key,workerWaitText(this.origin,a.box,a.request_id,a.ts,a.nonce))));
  await this.expireDue();
  const {slot,started}=await events.reserveWait(a.box,a.request_id,this.worker.keyId,a.nonce,a.ts);
  const stop=Math.min(Date.now()+windowMs,started+24000);
  try{while(!signal?.aborted){
   const r=await events.readiness(a.box,a.request_id,this.worker.keyId);
   if(!r){if(await events.expireWait(a.box,a.request_id,this.worker.keyId))return {state:'timed_out'};throw Error('denied')}
   must(r.expires>Date.now()&&!signal?.aborted);
   if(r.phase==='uploaded')return {state:'ready'};
   if(Date.now()>=stop){
    if(slot<3&&Date.now()<started+24000)return {state:'waiting'};
    if(await events.expireWait(a.box,a.request_id,this.worker.keyId))return {state:'timed_out'};
    const last=await events.readiness(a.box,a.request_id,this.worker.keyId);
    must(last?.phase==='uploaded');return {state:'ready'};
   }
   await new Promise(resolve=>setTimeout(resolve,Math.min(500,Math.max(1,stop-Date.now()),Math.max(1,r.expires-Date.now()))));
  }
  throw Error('denied');
  }catch(e){await events.failWait(a.box,a.request_id,this.worker.keyId);throw e}
 }
 async workerContext(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof'])&&hex(a.box,32)&&hex(a.request_id,32)&&hex(a.nonce,32)&&time(a.ts)&&Math.abs(a.ts-now)<=30000);
  const r=await this.row(a.request_id,now);must(r.box===a.box&&r.worker_key_id===this.worker.keyId&&['uploaded','claimed'].includes(r.state));
  must(safeEq(a.proof,await mac(this.worker.key,['dotdock/durable/worker/context/v1',this.origin,a.box,a.request_id,a.ts,a.nonce].join('\n'))));
  const receipt=rnd();const result=await this.db.batch([
   this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(r.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${lease}`).bind(r.box,a.nonce,Math.max(now,a.ts)+60000,receipt,r.box,...args(r))
  ]);must(result[1].meta.changes===1);return {box:r.box,owner:r.owner,scope:r.scope,grant:r.grant_id,request_id:r.request_id,expires:r.expires,revision:r.revision,state:r.state}
 }
 async claim(a,now=Date.now()){
  // This local candidate's worker identity is independent of owner and device.
  // A genuine production event dispatch/identity binding is still required.
  must(exact(a,['request_id','ts','nonce','proof'])&&hex(a.request_id,32)&&hex(a.nonce,32)&&time(a.ts)&&Math.abs(a.ts-now)<=30000);
  const r=await this.row(a.request_id,now);must(r.worker_key_id===this.worker.keyId&&safeEq(a.proof,await mac(this.worker.key,claimText(this.origin,r,a.ts,a.nonce))));
  const receipt=rnd();
  // Claim transaction consumes exact encrypted audio only once and erases it
  // before returning payload. Read source snapshot only while update wins CAS.
  const results=await this.db.batch([
   this.db.prepare(`UPDATE durable_voice SET state='claimed',claim_receipt=? WHERE request_id=? AND expires>? AND state='uploaded' AND expires>${dbNow} AND ${eventClaimGuard} AND ${lease}`).bind(receipt,r.request_id,now,...args(r)),
   this.db.prepare(`SELECT epk,iv,length,cipher FROM durable_voice WHERE request_id=? AND state='claimed' AND claim_receipt=? AND ${lease}`).bind(r.request_id,receipt,...args(r)),
   this.db.prepare("UPDATE durable_voice SET epk='',iv='',length=0,cipher='' WHERE request_id=? AND claim_receipt=?").bind(r.request_id,receipt)
  ]);
  must(results[0].meta.changes===1&&results[1].results?.length===1&&results[2].meta.changes===1);
  const x=results[1].results[0];must(hex(x.epk,130)&&hex(x.iv,24)&&hex(x.cipher,2*(x.length+16)));
  return {binding:{origin:this.origin,scope:r.scope,owner:r.owner,device:r.box,revision:r.revision,grant:r.grant_id,expires:r.expires},meta:{grant:r.grant_id,epk:x.epk,iv:x.iv,length:x.length},body:bytes(x.cipher),request_id:r.request_id};
 }
 // Synthetic lifecycle fixture only; do not expose this as a production route.
 async finishSyntheticFixture(owner,request,now=Date.now()){
  const r=await this.row(request,now);must(r.owner===owner);
  const x=await this.db.prepare(`UPDATE durable_voice SET state='complete' WHERE request_id=? AND owner=? AND state='claimed' AND expires>? AND ${lease}`).bind(request,owner,now,...args(r)).run();must(x.meta.changes===1);return true;
 }
 async cancel(owner,request){must(hex(owner,64)&&hex(request,32));const x=await this.db.prepare("UPDATE durable_voice SET state='revoked',epk='',iv='',length=0,cipher='' WHERE owner=? AND request_id=? AND state!='revoked' RETURNING request_id").bind(owner,request).first();
  if(x?.request_id===request)return true;
  const old=await this.db.prepare("SELECT request_id FROM durable_voice WHERE owner=? AND request_id=? AND state='revoked'").bind(owner,request).first();must(old?.request_id===request);return true;
 }
}
