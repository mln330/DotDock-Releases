// Local production candidate: synthetic reply fixture only. No user data,
// actual model invocation, HTTP, Site access changes, or third-party calls.
import {dbNow,readyDeadline} from './durable-voice.mjs';
import {publicView,publicText} from './public-view.mjs';
import {openKeys,encodeView} from './durable-d1.mjs';
const E=new TextEncoder();
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const rnd=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const must=v=>{if(!v)throw Error('denied')};
const validTime=(t,n)=>Number.isSafeInteger(t)&&Number.isSafeInteger(n)&&Math.abs(t-n)<=30000;
const eq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let v=0;for(let i=0;i<64;i++)v|=a.charCodeAt(i)^b.charCodeAt(i);return v===0};
const lease="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')";
const args=r=>[r.box,r.owner,r.revision];
const readyEvent=`EXISTS(SELECT 1 FROM durable_event_outbox e JOIN durable_event_subscription s ON s.box=e.box AND s.owner=e.owner AND s.revision=e.revision
 WHERE e.request_id=durable_voice_reply.request_id AND e.box=durable_voice_reply.box AND e.owner=durable_voice_reply.owner AND e.revision=durable_voice_reply.revision
 AND e.state IN ('dispatching','delivered') AND e.expires>${dbNow} AND s.state='armed' AND s.expires>${dbNow}
 AND (e.prewake=0 OR e.subscription_id=s.subscription_id) AND ${readyDeadline('e')})`;
const readyVoice=`EXISTS(SELECT 1 FROM durable_voice WHERE request_id=? AND owner=? AND box=? AND revision=? AND state='claimed' AND expires>? AND expires>${dbNow})`;
function vv(r,t){return [r.request_id,r.owner,r.box,r.revision,t]}
async function sha(b){return hx(await crypto.subtle.digest('SHA-256',b))}
async function mac(key,txt){const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(txt)))}
const ctx=(o,r)=>[o,r.owner,r.box,r.request_id,r.scope,r.grant_id,r.expires].join('\n');
export const audioProofText=(o,r,spDigest,wavDigest,ts,nonce)=>['dotdock/durable/reply/audio/v1',ctx(o,r),spDigest,wavDigest,ts,nonce].join('\n');
// Device learns only request_id and expires from its request; it never needs the phone grant or worker scope.
export const deviceReplyText=(o,r,ts,nonce)=>['dotdock/durable/reply/read/v1',o,r.owner,r.box,r.request_id,r.expires,ts,nonce].join('\n');
export const deviceStageText=(o,r,ts,nonce,stage)=>['dotdock/durable/reply/stage/v1',o,r.owner,r.box,r.request_id,r.expires,ts,nonce,stage].join('\n');
export const deviceAckText=(o,r,seq,ts,nonce)=>['dotdock/durable/reply/ack/v1',o,r.owner,r.box,r.request_id,r.expires,seq,ts,nonce].join('\n');
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
function wav(b){
 if(!(b instanceof Uint8Array)||b.byteLength<3244||b.byteLength>320044||b.byteLength%2)return false;
 const x=new DataView(b.buffer,b.byteOffset,b.byteLength),s=(n,len)=>String.fromCharCode(...b.subarray(n,n+len));
 return s(0,4)==='RIFF'&&s(8,8)==='WAVEfmt '&&s(36,4)==='data'&&x.getUint32(4,true)===b.length-8&&x.getUint32(16,true)===16&&x.getUint16(20,true)===1&&x.getUint16(22,true)===1&&x.getUint32(24,true)===16000&&x.getUint32(28,true)===32000&&x.getUint16(32,true)===2&&x.getUint16(34,true)===16&&x.getUint32(40,true)===b.length-44
}
async function audioKey(worker,origin,r){
 const material=await crypto.subtle.importKey('raw',bytes(worker.key),'HKDF',false,['deriveKey']);
 return crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:bytes(r.request_id),info:E.encode('dotdock/durable/reply/audio/v1\n'+ctx(origin,r))},material,{name:'AES-GCM',length:256},false,['encrypt','decrypt'])
}
export class DurableReply{
 constructor(db,wrap,origin,worker,spokenAnswers=true){must(hex(wrap,64)&&hex(worker.key,64)&&hex(worker.keyId,32)&&typeof spokenAnswers==='boolean');Object.assign(this,{db,wrap,origin,worker,spokenAnswers})}
 // On authenticated activity in OFF mode, erase any prior unconsumed
 // answer audio for this exact active device revision. Already consumed
 // nonempty digests remain playback evidence; revoked rows stay revoked.
 // Preserve visual wire/ACK. Complete only after the real visual ACK.
 async suppressPending(r,now=Date.now()){
  if(this.spokenAnswers)return;
  const liveVoice=`EXISTS(SELECT 1 FROM durable_voice v WHERE v.request_id=durable_voice_reply.request_id AND v.box=durable_voice_reply.box AND v.owner=durable_voice_reply.owner AND v.revision=durable_voice_reply.revision AND v.state='claimed' AND v.expires>? AND v.expires>${dbNow})`;
  await this.db.batch([
   this.db.prepare(`UPDATE durable_voice_reply SET audio_state='consumed',spoken_digest='',audio_iv='',audio_cipher='' WHERE box=? AND owner=? AND revision=? AND audio_state IN ('waiting','ready') AND expires>? AND expires>${dbNow} AND ${lease} AND ${liveVoice}`).bind(...args(r),now,...args(r),now),
   this.db.prepare(`UPDATE durable_voice SET state='complete' WHERE box=? AND owner=? AND revision=? AND state='claimed' AND expires>? AND expires>${dbNow} AND ${lease}
    AND EXISTS(SELECT 1 FROM durable_voice_reply a WHERE a.request_id=durable_voice.request_id AND a.box=durable_voice.box AND a.owner=durable_voice.owner AND a.revision=durable_voice.revision AND a.audio_state='consumed' AND a.spoken_digest='' AND a.device_delivered=1 AND a.expires>${dbNow})`).bind(...args(r),now,...args(r))
  ]);
 }
 async req(id,now){must(hex(id,32));const r=await this.db.prepare(`SELECT * FROM durable_voice WHERE request_id=? AND state='claimed' AND expires>? AND expires>${dbNow}`).bind(id,now).first();must(r);return r}
 async link(r){const l=await this.db.prepare("SELECT * FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active'").bind(...args(r)).first();must(l);return l}
 async reply(r,now){const x=await this.db.prepare('SELECT * FROM durable_voice_reply WHERE request_id=? AND box=? AND owner=? AND revision=? AND expires>?').bind(r.request_id,r.box,r.owner,r.revision,now).first();must(x);return x}
 async publishSynthetic(owner,req,view,spoken,now=Date.now()){
  must(hex(owner,64)&&view&&typeof view==='object'&&view.version===2&&view.view_id==='voice-'+req&&typeof view.title==='string'&&view.title.startsWith('Synthetic ')&&Array.isArray(view.nodes)&&view.nodes.length>=1&&view.nodes.length<=12&&typeof spoken==='string'&&E.encode(spoken).length<=180&&spoken.trim());
  return this.publishWire(owner,req,view,spoken,now);
 }
 async publishPublic(owner,req,view,spoken,attested,now=Date.now()){
  must(attested===true&&hex(owner,64)&&hex(req,32)&&publicText(spoken,160));
  return this.publishWire(owner,req,publicView(view,req),spoken,now);
 }
 async publishWire(owner,req,view,spoken,now){
  const raw=JSON.stringify(view);must(E.encode(raw).length<=6144);
  const r=await this.req(req,now);must(r.owner===owner);const l=await this.link(r);await this.suppressPending(r,now);const k=await openKeys(l,this.wrap),seq=l.seq+1,pub=rnd();must(Number.isSafeInteger(seq));
  const replyExpiry=Math.min(r.expires,now+120000);
  const wire=await encodeView(k,seq,raw,now,replyExpiry),digest=this.spokenAnswers?await sha(E.encode(spoken)):'';
  // Existing terminal state plus empty digest marks deliberately omitted
  // audio. Real consumption always retains its nonempty SHA256 digest.
  // Do not mark device_delivered until the exact rendering ACK.
  const guard="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active' AND seq=? AND publish_id=?)";
  const result=await this.db.batch([
   this.db.prepare(`UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND owner=? AND revision=? AND phase='active' AND seq=? AND ${readyVoice} AND NOT EXISTS(SELECT 1 FROM durable_voice_reply WHERE request_id=?)`).bind(seq,pub,...args(r),l.seq,...vv(r,now),req),
   this.db.prepare(`INSERT INTO durable_voice_reply(request_id,box,owner,revision,expires,seq,wire,spoken_digest,audio_state) SELECT ?,?,?,?,?,?,?,?,? WHERE ${guard} AND ${readyVoice}`).bind(req,r.box,owner,r.revision,replyExpiry,seq,wire,digest,this.spokenAnswers?'waiting':'consumed',...args(r),seq,pub,...vv(r,now))
  ]);
  must(result.every(x=>x.meta.changes===1));return {request_id:req,spoken_digest:digest,seq,...(!this.spokenAnswers?{audio_required:false}:{})}
 }
 async workerAudio(a,b,now=Date.now()){
  must(this.spokenAnswers&&a&&hex(a.request_id,32)&&hex(a.spoken_digest,64)&&hex(a.nonce,32)&&validTime(a.ts,now)&&wav(b));
  const r=await this.req(a.request_id,now),v=await this.reply(r,now);
  must(r.worker_key_id===this.worker.keyId&&v.audio_state==='waiting'&&eq(v.spoken_digest,a.spoken_digest));
  const d=await sha(b);must(eq(a.proof,await mac(this.worker.key,audioProofText(this.origin,r,a.spoken_digest,d,a.ts,a.nonce))));
  const iv=crypto.getRandomValues(new Uint8Array(12)),ct=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:E.encode(ctx(this.origin,r))},await audioKey(this.worker,this.origin,r),b);
  const x=await this.db.prepare(`UPDATE durable_voice_reply SET audio_state='ready',audio_iv=?,audio_cipher=? WHERE request_id=? AND spoken_digest=? AND audio_state='waiting' AND expires>? AND expires>${dbNow} AND ${lease} AND ${readyVoice}`).bind(hx(iv),hx(ct),r.request_id,a.spoken_digest,now,...args(r),...vv(r,now)).run();must(x.meta.changes===1);return true
 }
 async maybeComplete(r){
  await this.db.prepare("UPDATE durable_voice SET state='complete' WHERE request_id=? AND state='claimed' AND EXISTS(SELECT 1 FROM durable_voice_reply WHERE request_id=? AND device_delivered=1 AND audio_state='consumed')").bind(r.request_id,r.request_id).run()
 }
 // Read only phase metadata; exact owner, device revision, existing
 // encrypted reply expiry and current active link. No audio consumption.
 async playbackStillAuthorized(owner,request){
  const x=await this.db.prepare(`SELECT request_id FROM durable_voice_reply WHERE request_id=? AND owner=? AND audio_state='consumed' AND device_delivered=1 AND expires>${dbNow}
   AND ${readyEvent} AND EXISTS(SELECT 1 FROM durable_voice v JOIN durable_link l ON l.box=v.box AND l.owner=v.owner AND l.revision=v.revision
   WHERE v.request_id=durable_voice_reply.request_id AND v.owner=durable_voice_reply.owner AND v.box=durable_voice_reply.box AND v.revision=durable_voice_reply.revision
   AND v.state IN ('claimed','complete') AND v.expires>${dbNow} AND l.phase='active')`).bind(request,owner).first();return x?.request_id===request;
 }
 async playbackState(owner,request,now=Date.now()){
  const x=await this.db.prepare(`SELECT v.state AS voice_state,r.audio_state FROM durable_voice v
   JOIN durable_voice_reply r ON r.request_id=v.request_id AND r.owner=v.owner AND r.box=v.box AND r.revision=v.revision
   JOIN durable_link l ON l.box=v.box AND l.owner=v.owner AND l.revision=v.revision
   WHERE v.request_id=? AND v.owner=? AND v.state IN ('claimed','complete') AND l.phase='active'
   AND v.expires>? AND v.expires>${dbNow} AND r.expires>? AND r.expires>${dbNow} AND r.device_delivered=1`).bind(request,owner,now,now).first();must(x);
  if(!this.spokenAnswers)return 'unavailable';
  if(x.voice_state==='claimed'&&x.audio_state==='waiting')return 'waiting';
  if(x.voice_state==='claimed'&&x.audio_state==='ready')return 'ready';
  return 'unavailable';
 }
 // Caller MUST be signed-in exact owner; no public audio return.
 async playback(owner,request,now=Date.now(),requireEvent=false){
  must(this.spokenAnswers);
  const r=await this.req(request,now),v=await this.reply(r,now);
  must(r.owner===owner&&v.audio_state==='ready'&&hex(v.audio_iv,24)&&typeof v.audio_cipher==='string'&&v.audio_cipher.length<=2*(320044+16)&&hex(v.audio_cipher,v.audio_cipher.length));
  const claim=await this.db.prepare(`UPDATE durable_voice_reply SET audio_state='consumed',audio_iv='',audio_cipher='' WHERE request_id=? AND owner=? AND audio_state='ready' AND expires>? AND expires>${dbNow} AND ${lease} AND ${readyVoice} AND ${requireEvent?readyEvent+' AND device_delivered=1':'1'}`).bind(request,owner,now,...args(r),...vv(r,now)).run();must(claim.meta.changes===1);
  const plain=new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(v.audio_iv),additionalData:E.encode(ctx(this.origin,r))},await audioKey(this.worker,this.origin,r),bytes(v.audio_cipher)));
  if(!wav(plain)){plain.fill(0);throw Error('denied')}
  await this.maybeComplete(r);return plain
 }
 async nonceBatch(r,a,now,receipt){return [
  this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(r.box,now),
  this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${lease}`).bind(r.box,a.nonce,Math.max(now,a.ts)+60000,receipt,r.box,...args(r))
 ]}
 async devicePoll(a,now=Date.now()){
  must(exact(a,['request_id','box','nonce','ts','proof'])&&hex(a.request_id,32)&&hex(a.box,32)&&hex(a.nonce,32)&&validTime(a.ts,now));
  // Uploaded permits a truthful queue receipt before the one-use claim;
  // no audio, private content or reply is returned before claim.
  const r=await this.db.prepare("SELECT * FROM durable_voice WHERE request_id=? AND state IN ('uploaded','claimed') AND expires>?").bind(a.request_id,now).first();must(r);
  const l=await this.link(r),k=await openKeys(l,this.wrap);
  must(a.box===r.box&&eq(a.proof,await mac(k.reader,deviceReplyText(this.origin,r,a.ts,a.nonce))));
  const receipt=rnd(),batch=await this.nonceBatch(r,a,now,receipt);
  const result=await this.db.batch([...batch,this.db.prepare(`SELECT wire FROM durable_voice_reply WHERE request_id=? AND owner=? AND box=? AND revision=? AND expires>? AND expires>${dbNow} AND device_delivered=0 AND audio_state!='revoked' AND ${lease} AND ${readyVoice} AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?)`).bind(r.request_id,r.owner,r.box,r.revision,now,...args(r),...vv(r,now),r.box,a.nonce,receipt),
   this.db.prepare(`SELECT CASE WHEN v.state='claimed' THEN 'processing' WHEN e.state='failed' THEN 'failed' ELSE 'queued' END AS stage
    FROM durable_voice v JOIN durable_event_outbox e ON e.request_id=v.request_id AND e.box=v.box AND e.owner=v.owner AND e.revision=v.revision
    JOIN durable_event_subscription s ON s.box=v.box AND s.owner=v.owner AND s.revision=v.revision AND s.state='armed' AND s.expires>?
    WHERE v.request_id=? AND v.owner=? AND v.box=? AND v.revision=? AND v.expires>? AND e.expires>?
    AND v.state IN ('uploaded','claimed') AND e.state IN ('queued','dispatching','delivered','failed')
    AND ${lease} AND NOT EXISTS(SELECT 1 FROM durable_voice_reply WHERE request_id=v.request_id)
    AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?)`).bind(now,r.request_id,r.owner,r.box,r.revision,now,now,...args(r),r.box,a.nonce,receipt)]);
  must(result[1].meta.changes===1);await this.suppressPending(r,now);
  if(result[2].results?.length===1&&result[2].results[0].wire)return {status:200,body:result[2].results[0].wire};
  must(result[3].results?.length===1);const stage=result[3].results[0].stage;
  must(['queued','processing','failed'].includes(stage));
  return {status:202,body:JSON.stringify({stage,proof:await mac(k.reader,deviceStageText(this.origin,r,a.ts,a.nonce,stage))})};
 }
 // Current fixtures and any in-process callers retain their original
 // reply-only contract; HTTP uses devicePoll for backwards-compatible 202.
 async deviceRead(a,now=Date.now()){const p=await this.devicePoll(a,now);must(p.status===200);return p.body;}
 // A lost HTTPS response does not consume voice display ciphertext. The exact
 // signed, sequence-bound render acknowledgement consumes it. Fresh nonce
 // retries after a lost ACK response are idempotent until request expiry.
 async deviceAck(a,now=Date.now()){
  must(exact(a,['request_id','box','seq','nonce','ts','proof'])&&hex(a.request_id,32)&&hex(a.box,32)&&Number.isSafeInteger(a.seq)&&a.seq>0&&hex(a.nonce,32)&&validTime(a.ts,now));
  const r=await this.db.prepare("SELECT * FROM durable_voice WHERE request_id=? AND state IN ('claimed','complete') AND expires>?").bind(a.request_id,now).first();must(r);
  const l=await this.link(r),k=await openKeys(l,this.wrap);must(a.box===r.box&&eq(a.proof,await mac(k.reader,deviceAckText(this.origin,r,a.seq,a.ts,a.nonce))));
  const receipt=rnd(),batch=await this.nonceBatch(r,a,now,receipt),guard="EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?)";
  const result=await this.db.batch([...batch,
   this.db.prepare(`UPDATE durable_voice_reply SET device_delivered=1,wire='' WHERE request_id=? AND seq=? AND owner=? AND box=? AND revision=? AND expires>? AND expires>${dbNow} AND audio_state!='revoked' AND ${lease} AND ${guard}`).bind(r.request_id,a.seq,r.owner,r.box,r.revision,now,...args(r),r.box,a.nonce,receipt)
  ]);must(result[1].meta.changes===1&&result[2].meta.changes===1);await this.suppressPending(r,now);await this.maybeComplete(r);return {acked:true,seq:a.seq};
 }
}
