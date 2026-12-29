// New protected-gateway candidate only; the existing public relay is untouched.
// Exactly one physical-device-authorized raw capture and encrypted playback.
import {openKeys} from './durable-d1.mjs';
const E=new TextEncoder(),hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join(''),bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
const must=v=>{if(!v)throw Error('denied')},rnd=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const eq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let m=0;for(let i=0;i<64;i++)m|=a.charCodeAt(i)^b.charCodeAt(i);return m===0};
async function mac(k,t){const key=await crypto.subtle.importKey('raw',bytes(k),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',key,E.encode(t)))}
const sha=async b=>hx(await crypto.subtle.digest('SHA-256',b));
const lease="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')";
export const nativeAudioProofText=(op,origin,r,a,extra=[])=>['dotdock/native-audio/'+op+'/v1',origin,r.owner,r.box,r.request_id,r.expires,a.ts,a.nonce,...extra].join('\n');
export class NativeAudioChannel {
 constructor({db,wrap,origin,voice,reply,events,authorizeNativeAudio}){
  must(typeof authorizeNativeAudio==='function'&&voice&&reply&&events);Object.assign(this,{db,wrap,origin,voice,reply,events,authorizeNativeAudio});
 }
 async proof(op,a,now,extra=[]){
  must(hex(a.box,32)&&hex(a.request_id,32)&&hex(a.nonce,32)&&Number.isSafeInteger(a.ts)&&Math.abs(a.ts-now)<=30000);
  const r=op==='cancel'?await this.db.prepare("SELECT * FROM durable_voice WHERE request_id=? AND expires>?").bind(a.request_id,now-30000).first():await this.voice.row(a.request_id,now);must(r&&r.box===a.box);
  const l=await this.db.prepare('SELECT * FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase=\'active\'').bind(r.box,r.owner,r.revision).first();must(l);
  const k=await openKeys(l,this.wrap);
  must(eq(a.proof,await mac(k.reader,nativeAudioProofText(op,this.origin,r,a,extra))));
  must(await this.authorizeNativeAudio({owner:r.owner,box:r.box,revision:r.revision,request_id:r.request_id})===true&&(op==='cancel'||await this.events.isArmed(r.box)));
  const receipt=rnd(),out=await this.db.batch([
   this.db.prepare('DELETE FROM durable_nonce WHERE box=? AND until_ms<=?').bind(r.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${lease}`).bind(r.box,a.nonce,Math.max(now,a.ts)+60000,receipt,r.box,r.box,r.owner,r.revision)
  ]);must(out[1].meta.changes===1);return {r,k}
 }
 async offer(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof']));
  const {r}=await this.proof('offer',a,now);return this.voice.offer(r.owner,r.request_id,now)
 }
 async reserve(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof','grant','epk','iv','length','digest'])&&hex(a.grant,32)&&hex(a.epk,130)&&a.epk.startsWith('04')&&hex(a.iv,24)&&hex(a.digest,64)&&Number.isSafeInteger(a.length)&&a.length>=3244&&a.length<=320044&&a.length%2===0);
  const {r}=await this.proof('upload',a,now,[a.grant,a.epk,a.iv,a.length,a.digest]);must(r.grant_id===a.grant);
  await this.voice.reserve(r.owner,{grant:a.grant,epk:a.epk,iv:a.iv,length:a.length},now);
  // Only the host route holds this returned reservation, never a client token.
  return {owner:r.owner,box:r.box,request_id:r.request_id,grant:a.grant,length:a.length,digest:a.digest,expires:r.expires}
 }
 async upload(r,b,now=Date.now()){
  must(now<r.expires&&b instanceof Uint8Array&&b.length===r.length+16&&eq(await sha(b),r.digest));
  const x=await this.voice.upload(r.owner,r.grant,b,now);must(x.request_id===r.request_id);
  let wake='queued';try{
   const early=await this.events.prewakeState?.(x.request_id);
   if(early?.prewake===1){must(['dispatching','delivered'].includes(early.state));}
   else await this.events.dispatch(x.request_id);
  }catch{wake='failed'}return {...x,wake}
 }
 async cancel(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof']));
  const {r}=await this.proof('cancel',a,now);return {cancelled:await this.voice.cancel(r.owner,r.request_id)}
 }
 async playback(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof']));
  const {r,k}=await this.proof('playback',a,now);
  await this.reply.suppressPending(r,now);
  return this.playbackWire(r,k,a,now)
 }
 // Distinct proof domain preserves old clients: only explicit v2 poll can
 // receive authenticated status. Never retry a failed/ambiguous consume.
 async playbackPoll(a,now=Date.now()){
  must(exact(a,['box','request_id','ts','nonce','proof']));
  const {r,k}=await this.proof('playback-poll',a,now);
  await this.reply.suppressPending(r,now);
  const stage=await this.reply.playbackState(r.owner,r.request_id,now);
  if(stage!=='unavailable')must(await this.events.permitsContext(r.box,r.request_id));
  if(stage==='ready')return {status:200,wire:await this.playbackWire(r,k,a,now,true)};
  must(stage==='waiting'||stage==='unavailable');
  return {status:202,body:{audio:stage,proof:await mac(k.reader,nativeAudioProofText('playback-stage',this.origin,r,a,[stage]))}}
 }
 async playbackWire(r,k,a,now,requireEvent=false){
  const plain=await this.reply.playback(r.owner,r.request_id,now,requireEvent);
  const iv=crypto.getRandomValues(new Uint8Array(12)),aad=E.encode(['dotdock/native-audio/playback/v1',this.origin,r.owner,r.box,r.request_id,r.expires,a.nonce,plain.length].join('\n'));
  try{
   // Domain distinct AAD plus fresh IV under the already sealed per-device
   // status key; never send plaintext PCM over network or to unbound client.
   const key=await crypto.subtle.importKey('raw',bytes(k.status),'AES-GCM',false,['encrypt']);
   const ct=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad,tagLength:128},key,plain));
   const b=new Uint8Array(iv.length+ct.length);b.set(iv);b.set(ct,iv.length);
   if(requireEvent&&!await this.reply.playbackStillAuthorized(r.owner,r.request_id)){b.fill(0);throw Error('denied')}return b
  }finally{plain.fill(0)}
 }
}
