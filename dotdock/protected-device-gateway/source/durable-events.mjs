// Isolated candidate for verified provider events: no live remote callback
// unless a host has explicitly supplied its trusted provider fetch capability.
// Only opaque identifiers; no audio, prompts, data, account records or actions.

import {dbNow,readyDeadline} from './durable-voice.mjs';
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s),must=v=>{if(!v)throw Error('denied')},hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join(''),bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16)),rnd=()=>hx(crypto.getRandomValues(new Uint8Array(24)));
const b64=b=>btoa(String.fromCharCode(...b)),exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const DAY=86400000;
export const definition={name:'dotdock.voice_ready',description:'Owner-authorized DotDock voice request. Recording may still be in progress; wait only for this exact request. Public-information commissioning only; claim exact request once, no account record access or external actions.',delivery:['webhook'],inputSchema:{type:'object',properties:{},additionalProperties:false},payloadSchema:{type:'object',properties:{box:{type:'string'},request_id:{type:'string'}},required:['box','request_id'],additionalProperties:false}};
function callbackUrl(s){must(typeof s==='string'&&s.length<=2048);const u=new URL(s);must(u.protocol==='https:'&&u.hostname==='connectors.api.openai.com'&&!u.port&&!u.username&&!u.password&&!u.hash&&u.pathname.length>=2&&!u.pathname.startsWith('//')&&(u.pathname+u.search).length<=1024&&/^[!-~]+$/.test(u.pathname+u.search)&&!/[\\#]/.test(u.pathname+u.search));return u.href}
function secretKey(s){must(typeof s==='string'&&s.startsWith('whsec_')&&s.length<=100);const raw=s.slice(6),k=Uint8Array.from(atob(raw),c=>c.charCodeAt(0));must(k.length>=24&&k.length<=64&&b64(k)===raw);return k}
async function sha(v){return hx(await crypto.subtle.digest('SHA-256',E.encode(v)))}
const active="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')";
const bound=s=>[s.box,s.owner,s.revision];
export class DurableEvents{
 constructor({db,origin,wrap,providerFetch,clock=Date.now}){must(/^https:\/\/[a-z0-9.-]+$/.test(origin)&&hex(wrap,64)&&typeof providerFetch==='function');this.db=db;this.origin=origin;this.wrap=wrap;this.providerFetch=providerFetch;this.clock=clock}
 async id(box,owner,url){return 'sub_'+await sha(JSON.stringify(['dotdock/durable/events/v1',this.origin,box,owner,url,definition.name]))}
 aad(r){return E.encode(JSON.stringify(['dotdock/durable/events/v1',this.origin,r.box,r.owner,r.revision,r.subscription_id,r.expires]))}
 async seal(r,value){const k=await crypto.subtle.importKey('raw',bytes(this.wrap),'AES-GCM',false,['encrypt']),iv=crypto.getRandomValues(new Uint8Array(12));return JSON.stringify([hx(iv),hx(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:this.aad(r)},k,E.encode(JSON.stringify(value))))])}
 async open(r){const x=JSON.parse(r.wrapped);must(Array.isArray(x)&&x.length===2&&hex(x[0],24)&&typeof x[1]==='string'&&x[1].length<=16384&&x[1].length%2===0&&hex(x[1],x[1].length));const k=await crypto.subtle.importKey('raw',bytes(this.wrap),'AES-GCM',false,['decrypt']);const v=JSON.parse(D.decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(x[0]),additionalData:this.aad(r)},k,bytes(x[1]))));must(exact(v,['url','secret'])&&callbackUrl(v.url)===v.url&&await this.id(r.box,r.owner,v.url)===r.subscription_id);secretKey(v.secret).fill(0);return v}
 async post(sub,row,id,payload,deadline,challenge=''){
  const url=callbackUrl(sub.url),t=this.clock(),ts=String(Math.floor(t/1000)),body=JSON.stringify(payload),kb=secretKey(sub.secret);must(deadline>t);
  const key=await crypto.subtle.importKey('raw',kb,{name:'HMAC',hash:'SHA-256'},false,['sign']);kb.fill(0);const sig=b64(new Uint8Array(await crypto.subtle.sign('HMAC',key,E.encode(id+'.'+ts+'.'+body))));
  const ac=new AbortController(),timer=setTimeout(()=>ac.abort(),Math.min(5000,deadline-t));let reader;
  try{const r=await this.providerFetch(url,{method:'POST',headers:{'Content-Type':'application/json','webhook-id':id,'webhook-timestamp':ts,'webhook-signature':'v1,'+sig,'X-MCP-Subscription-Id':row.subscription_id},body:E.encode(body),redirect:'manual',signal:ac.signal});console.log('DD event provider HTTP',r.status);must(r.status>=200&&r.status<300&&!r.redirected&&(!r.url||r.url===url)&&this.clock()<deadline);
   console.log('DD event provider response',r.status);if(challenge){must((r.headers.get('content-type')||'').split(';')[0].trim()==='application/json'&&r.body);reader=r.body.getReader();const out=new Uint8Array(2048);let used=0;for(;;){const x=await reader.read();if(x.done)break;must(x.value.length>0&&used+x.value.length<=out.length);out.set(x.value,used);used+=x.value.length}const v=JSON.parse(D.decode(out.subarray(0,used)));must(exact(v,['challenge'])&&v.challenge===challenge)}else if(r.body)await r.body.cancel();must(this.clock()<deadline);
  }finally{clearTimeout(timer);if(reader){try{await reader.cancel()}catch{}try{reader.releaseLock()}catch{}}}
 }
 async subscribe(owner,box,delivery,record=async()=>{}){
  const now=this.clock();console.log('DD event subscribe validation');must(hex(owner,64)&&hex(box,32)&&exact(delivery,['mode','url','secret'])&&delivery.mode==='webhook');const url=callbackUrl(delivery.url);secretKey(delivery.secret).fill(0);
  await record('callback_validated');console.log('DD event subscribe callback fields validated');const l=await this.db.prepare("SELECT box,owner,revision FROM durable_link WHERE box=? AND owner=? AND phase='active'").bind(box,owner).first();must(l);
  await record('active_link');console.log('DD event subscribe active link');const r={...l,subscription_id:await this.id(box,owner,url),expires:now+30*DAY};const wrapped=await this.seal(r,{url,secret:delivery.secret});
  // Bound renewal only; don't let a different callback overwrite active one.
  const old=await this.db.prepare('SELECT * FROM durable_event_subscription WHERE box=?').bind(box).first();
  must(!old||old.state==='revoked'||(old.subscription_id===r.subscription_id&&old.owner===owner&&old.revision===r.revision&&old.state==='armed'));
  const token=old?.wrapped??'';
  const res=await this.db.prepare(`INSERT INTO durable_event_subscription(box,owner,revision,subscription_id,expires,state,wrapped) SELECT ?,?,?,?,?,'verifying',? WHERE ${active} ON CONFLICT(box) DO UPDATE SET owner=excluded.owner,revision=excluded.revision,subscription_id=excluded.subscription_id,expires=excluded.expires,state='verifying',wrapped=excluded.wrapped WHERE durable_event_subscription.wrapped=? AND durable_event_subscription.state!='verifying'`).bind(...bound(r),r.subscription_id,r.expires,wrapped,...bound(r),token).run();must(res.meta.changes===1);await record('reserved');console.log('DD event subscription reserved');
  try{const challenge=rnd();await this.post({url,secret:delivery.secret},r,'msg_verification_'+rnd(),{type:'verification',challenge},Math.min(r.expires,now+15000),challenge);
   const done=await this.db.prepare(`UPDATE durable_event_subscription SET state='armed' WHERE box=? AND owner=? AND revision=? AND subscription_id=? AND wrapped=? AND state='verifying' AND ${active}`).bind(...bound(r),r.subscription_id,wrapped,...bound(r)).run();must(done.meta.changes===1);await record('armed');return {id:r.subscription_id,refreshBefore:new Date(r.expires-DAY).toISOString(),cursor:null,truncated:false};
  }catch(e){await record('failed');console.log('DD event verification failed',e?.name??'Error');await this.db.prepare("UPDATE durable_event_subscription SET state='revoked',wrapped='' WHERE box=? AND owner=? AND wrapped=? AND state='verifying'").bind(box,owner,wrapped).run();throw Error('denied')}
 }
 async unsubscribe(owner,box,url){must(hex(owner,64)&&hex(box,32));const id=await this.id(box,owner,callbackUrl(url));const result=await this.db.batch([this.db.prepare("UPDATE durable_event_subscription SET state='revoked',wrapped='' WHERE box=? AND owner=? AND subscription_id=? AND state!='revoked'").bind(box,owner,id),this.db.prepare("UPDATE durable_event_outbox SET state='revoked' WHERE box=? AND owner=? AND (state IN ('queued','dispatching') OR (prewake=1 AND state='delivered')) AND EXISTS(SELECT 1 FROM durable_event_subscription WHERE box=? AND owner=? AND subscription_id=? AND state='revoked')").bind(box,owner,box,owner,id)]);/* Unsubscription is idempotent. A stale or unknown callback does not change the active subscription and needs no retry. */return {}}
 async dispatch(request){
  let phase='start';try { const now=this.clock();must(hex(request,32));console.log('DD event dispatch start');phase='outbox_lookup';const r=await this.db.prepare(`SELECT * FROM durable_event_outbox WHERE request_id=? AND state='queued' AND expires>?`).bind(request,now).first();must(r);console.log('DD event dispatch queued');phase='subscription_lookup';
  const s=await this.db.prepare(`SELECT * FROM durable_event_subscription WHERE box=? AND owner=? AND revision=? AND state='armed' AND expires>? AND ${active}`).bind(...bound(r),now,...bound(r)).first();must(s&&(r.prewake===0||r.subscription_id===s.subscription_id));console.log('DD event dispatch subscription');phase='reserve';
  const result=await this.db.prepare(`UPDATE durable_event_outbox SET state='dispatching' WHERE request_id=? AND state='queued' AND expires>? AND ${active} AND EXISTS(SELECT 1 FROM durable_event_subscription WHERE box=? AND owner=? AND revision=? AND state='armed' AND wrapped=? AND expires>?) AND EXISTS(SELECT 1 FROM durable_voice WHERE request_id=? AND (state='uploaded' OR (durable_event_outbox.prewake=1 AND state IN ('requested','offered','uploading'))) AND expires>?)`).bind(request,now,...bound(r),...bound(r),s.wrapped,now,request,now).run();must(result.meta.changes===1);console.log('DD event dispatch reserved');phase='decrypt';
  try{const sub=await this.open(s);phase='recheck';const still=await this.db.prepare(`SELECT request_id FROM durable_event_outbox WHERE request_id=? AND state='dispatching' AND expires>? AND ${active} AND EXISTS(SELECT 1 FROM durable_event_subscription WHERE box=? AND owner=? AND revision=? AND state='armed' AND wrapped=? AND expires>?)`).bind(request,this.clock(),...bound(r),...bound(r),s.wrapped,this.clock()).first();must(still);phase='post';await this.post(sub,s,r.event_id,{eventId:r.event_id,name:definition.name,timestamp:new Date(now).toISOString(),data:{box:r.box,request_id:request},cursor:null},Math.min(r.expires,s.expires));phase='delivered';
   const d=await this.db.prepare(`UPDATE durable_event_outbox SET state='delivered' WHERE request_id=? AND state='dispatching' AND ${active}`).bind(request,...bound(r)).run();must(d.meta.changes===1);return true;
  }catch{await this.db.prepare("UPDATE durable_event_outbox SET state='failed' WHERE request_id=? AND state='dispatching'").bind(request).run();throw Error('denied')}
 }catch(e){const m=String(e?.message??'');const kind=/incomplete input/i.test(m)?'sql_incomplete':/bind|parameter/i.test(m)?'sql_bind':/no such table|column/i.test(m)?'sql_schema':/not authorized/i.test(m)?'sql_denied':/D1_ERROR|SQLITE/i.test(m)?'sql_other':m==='denied'?'guard':e?.name==='TypeError'?'type':'other';console.log('DD event dispatch failed',phase,kind);throw Error('denied')}
 }
 async isArmed(box,now=this.clock()){if(!hex(box,32))return false;return !!await this.db.prepare("SELECT s.box FROM durable_event_subscription s JOIN durable_link l ON l.box=s.box AND l.owner=s.owner AND l.revision=s.revision WHERE s.box=? AND s.state='armed' AND s.expires>? AND l.phase='active'").bind(box,now).first()}
 // Only pre-authorized event work may wait. No claims or raw audio here.
 async readiness(box,request,workerId){
  const now=this.clock();return await this.db.prepare(`SELECT v.state AS phase,e.prewake,e.wait_count,v.expires
   FROM durable_event_outbox e JOIN durable_voice v ON v.request_id=e.request_id AND v.box=e.box AND v.owner=e.owner AND v.revision=e.revision
   JOIN durable_event_subscription s ON s.box=e.box AND s.owner=e.owner AND s.revision=e.revision
   JOIN durable_link l ON l.box=e.box AND l.owner=e.owner AND l.revision=e.revision
   WHERE e.box=? AND e.request_id=? AND v.worker_key_id=? AND e.state IN ('dispatching','delivered')
   AND e.expires>${dbNow} AND v.expires>${dbNow} AND s.state='armed' AND s.expires>${dbNow} AND l.phase='active' AND (e.prewake=0 OR e.subscription_id=s.subscription_id)
   AND ((v.state='uploaded' AND ${readyDeadline('e')}) OR (e.prewake=1 AND v.state IN ('requested','offered','uploading') AND (e.wait_started=0 OR ${dbNow}<e.wait_started+24000)))`).bind(box,request,workerId).first();
 }
 async reserveWait(box,request,workerId,nonce,ts){
  const now=this.clock(),r=await this.db.prepare("SELECT box,owner,revision FROM durable_voice WHERE request_id=? AND box=? AND worker_key_id=? AND expires>?").bind(request,box,workerId,now).first();must(r);
  const receipt=hx(crypto.getRandomValues(new Uint8Array(16)));
  const out=await this.db.batch([
   this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${active}`).bind(box,nonce,Math.max(now,ts)+60000,receipt,box,...bound(r)),
   this.db.prepare(`UPDATE durable_event_outbox SET wait_count=wait_count+1,wait_started=CASE WHEN wait_started=0 THEN ${dbNow} ELSE wait_started END WHERE request_id=? AND box=? AND owner=? AND revision=? AND state IN ('dispatching','delivered') AND expires>${dbNow} AND wait_count<3 AND ${active}
    AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?)
    AND EXISTS(SELECT 1 FROM durable_event_subscription WHERE box=? AND owner=? AND revision=? AND state='armed' AND expires>${dbNow} AND (durable_event_outbox.prewake=0 OR durable_event_outbox.subscription_id=durable_event_subscription.subscription_id))
    AND EXISTS(SELECT 1 FROM durable_voice WHERE box=? AND request_id=? AND worker_key_id=? AND expires>${dbNow} AND ((state='uploaded' AND ${readyDeadline('durable_event_outbox')}) OR (durable_event_outbox.prewake=1 AND state IN ('requested','offered','uploading') AND (durable_event_outbox.wait_started=0 OR ${dbNow}<durable_event_outbox.wait_started+24000)))) RETURNING wait_count,wait_started`).bind(request,...bound(r),...bound(r),box,nonce,receipt,...bound(r),box,request,workerId)
  ]);must(out[1].meta.changes===1&&out[2].results?.length===1);
  const {wait_count:slot,wait_started:started}=out[2].results[0];must((slot===1||slot===2||slot===3)&&Number.isSafeInteger(started)&&started>0&&started<=this.clock()+1000);return {slot,started};
 }
 async expireWait(box,request,workerId){
  const now=this.clock();
  const x=await this.db.prepare(`UPDATE durable_event_outbox SET state='failed'
   WHERE box=? AND request_id=? AND prewake=1 AND (wait_count=3 OR (wait_started>0 AND wait_started+24000<=${dbNow})) AND state IN ('dispatching','delivered') AND expires>${dbNow}
   AND EXISTS(SELECT 1 FROM durable_voice v JOIN durable_link l ON l.box=v.box AND l.owner=v.owner AND l.revision=v.revision
   WHERE v.request_id=durable_event_outbox.request_id AND v.box=durable_event_outbox.box AND v.owner=durable_event_outbox.owner AND v.revision=durable_event_outbox.revision
   AND v.worker_key_id=? AND v.expires>${dbNow} AND l.phase='active' AND v.state IN ('requested','offered','uploading'))
   RETURNING request_id`).bind(box,request,workerId).first();
  return x?.request_id===request;
 }
 async failWait(box,request,workerId){
  // Only called after successfully consuming an authenticated wait nonce.
  // An aborted/failed waiter never leaves a claimable capture.
  const exact=`EXISTS(SELECT 1 FROM durable_voice v WHERE v.request_id=durable_event_outbox.request_id AND v.box=durable_event_outbox.box AND v.owner=durable_event_outbox.owner AND v.revision=durable_event_outbox.revision AND v.worker_key_id=? AND v.state IN ('requested','offered','uploading','uploaded'))`;
  await this.db.batch([
   this.db.prepare(`UPDATE durable_event_outbox SET state='failed' WHERE box=? AND request_id=? AND prewake=1 AND state IN ('dispatching','delivered') AND ${exact}`).bind(box,request,workerId),
   this.db.prepare(`UPDATE durable_voice SET epk='',iv='',length=0,cipher='' WHERE box=? AND request_id=? AND worker_key_id=? AND state IN ('requested','offered','uploading','uploaded') AND EXISTS(SELECT 1 FROM durable_event_outbox e WHERE e.request_id=durable_voice.request_id AND e.box=durable_voice.box AND e.owner=durable_voice.owner AND e.revision=durable_voice.revision AND e.prewake=1 AND e.state='failed')`).bind(box,request,workerId)
  ]);
 }
 async prewakeState(request){return this.db.prepare("SELECT prewake,state FROM durable_event_outbox WHERE request_id=?").bind(request).first()}
 async permitsContext(box,request){return this.permitsState(box,request,false)}
 async permitsClaim(box,request){return this.permitsState(box,request,true)}
 async permitsState(box,request,unclaimed){const r=await this.db.prepare(`SELECT e.* FROM durable_event_outbox e JOIN durable_event_subscription s ON s.box=e.box AND s.owner=e.owner AND s.revision=e.revision JOIN durable_link l ON l.box=e.box AND l.revision=e.revision AND l.owner=e.owner JOIN durable_voice v ON v.request_id=e.request_id AND v.box=e.box AND v.owner=e.owner AND v.revision=e.revision WHERE e.box=? AND e.request_id=? AND e.state IN ('dispatching','delivered') AND e.expires>${dbNow} AND s.state='armed' AND s.expires>${dbNow} AND l.phase='active' AND v.expires>${dbNow} AND (e.prewake=0 OR e.subscription_id=s.subscription_id) AND ${readyDeadline('e')} AND v.state IN ('uploaded','claimed') AND (?=0 OR v.state='uploaded')`).bind(box,request,unclaimed?1:0).first();return !!r}
}
