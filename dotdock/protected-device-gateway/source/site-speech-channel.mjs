// Internal only: owner/event/attested request guards, existing one-use capture
// CAS, exact grant encryption, API call budget, and existing encrypted playback.
import {claimText} from './durable-voice.mjs';
import {audioProofText} from './durable-reply.mjs';
import {validSpeechWav} from './openai-speech.mjs';
const E=new TextEncoder(),must=v=>{if(!v)throw Error('denied')};
const hex=(v,n)=>typeof v==='string'&&v.length===n&&/^[a-f0-9]+$/.test(v);
const bytes=v=>Uint8Array.from(v.match(/../g),x=>parseInt(x,16));
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const rnd=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const sha=async b=>hx(await crypto.subtle.digest('SHA-256',b));
async function mac(k,t){const raw=bytes(k);try{const key=await crypto.subtle.importKey('raw',raw,{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',key,E.encode(t)))}finally{raw.fill(0)}}
const same=(a,b)=>['request_id','box','owner','scope','grant_id','expires','revision','worker_key_id','recipient'].every(k=>a[k]===b[k]);
export async function openSiteCapture(c,privateKey,r,origin){
 const b=c.binding,m=c.meta;must(c.request_id===r.request_id&&b.origin===origin&&b.scope===r.scope&&b.owner===r.owner&&b.device===r.box&&b.revision===r.revision&&b.grant===r.grant_id&&b.expires===r.expires&&m.grant===r.grant_id&&hex(m.epk,130)&&m.epk.startsWith('04')&&hex(m.iv,24)&&Number.isSafeInteger(m.length)&&m.length>=3244&&m.length<=320044&&m.length%2===0&&c.body instanceof Uint8Array&&c.body.length===m.length+16);
 const context=[origin,r.scope,r.owner,r.box,r.grant_id,r.expires].join('\n'),peer=await crypto.subtle.importKey('raw',bytes(m.epk),{name:'ECDH',namedCurve:'P-256'},false,[]);
 let shared,plain;
 try{shared=new Uint8Array(await crypto.subtle.deriveBits({name:'ECDH',public:peer},privateKey,256));const material=await crypto.subtle.importKey('raw',shared,'HKDF',false,['deriveKey']);
  const key=await crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:bytes(r.grant_id),info:E.encode('dotdock/phone-raw/v1\n'+context)},material,{name:'AES-GCM',length:256},false,['decrypt']);
  plain=new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(m.iv),additionalData:E.encode(['dotdock/phone-raw/v1',context,m.epk,m.iv,m.length].join('\n')),tagLength:128},key,c.body));must(validSpeechWav(plain));return plain
 }catch{plain?.fill(0);throw Error('denied')}finally{shared?.fill(0);c.body.fill(0)}
}
export class SiteSpeechChannel{
 constructor({db,origin,voice,reply,events,config,authorize}){Object.assign(this,{db,origin,voice,reply,events,config,authorize})}
 async check(owner,box,request,prior=null,state='claimed'){
  must(hex(owner,64)&&hex(box,32)&&hex(request,32));const r=await this.voice.row(request,Date.now());
  must(r.owner===owner&&r.box===box&&r.worker_key_id===this.config.worker.keyId&&r.recipient===this.config.worker.recipient&&r.state===state&&(!prior||same(r,prior))&&await this.authorize(r)&&await (state==='uploaded'?this.events.permitsClaim(box,request):this.events.permitsContext(box,request)));return r
 }
 async budget(r,phase){
  must(phase==='asr'||phase==='tts');const now=Date.now(),day=new Date(now).toISOString().slice(0,10);
  // Count attempts (including failures). Durable unique request+phase prevents
  // repeated provider spend. Atomic daily cap, scoped active device lease.
  await this.db.prepare('DELETE FROM durable_openai_audio_budget WHERE reserved_ms<?').bind(now-3*86400000).run();
  const x=await this.db.prepare(`INSERT OR IGNORE INTO durable_openai_audio_budget(request_id,phase,day,box,reserved_ms)
   SELECT ?,?,?,?,? WHERE (SELECT COUNT(*) FROM durable_openai_audio_budget WHERE day=?)<?
   AND EXISTS(SELECT 1 FROM durable_voice v JOIN durable_link l ON l.box=v.box AND l.owner=v.owner AND l.revision=v.revision
   WHERE v.request_id=? AND v.box=? AND v.owner=? AND v.revision=? AND v.state='claimed' AND v.expires>? AND l.phase='active')
   RETURNING request_id`).bind(r.request_id,phase,day,r.box,now,day,this.config.limit,r.request_id,r.box,r.owner,r.revision,now).first();
  must(x?.request_id===r.request_id)
 }
 async claim(owner,box,request){
  const r=await this.check(owner,box,request,null,'uploaded'),ts=Date.now(),nonce=rnd();
  const c=await this.voice.claim({request_id:request,ts,nonce,proof:await mac(this.config.worker.key,claimText(this.origin,r,ts,nonce))},ts);let wav;
  try{
   await this.check(owner,box,request,r);await this.budget(r,'asr');
   wav=await openSiteCapture(c,this.config.privateKey,r,this.origin);
   await this.check(owner,box,request,r);
   const text=await this.config.provider.transcribe(wav,r.expires);
   await this.check(owner,box,request,r);
   return {box,request_id:request,recognized:!!text,text:text||null,expires:r.expires}
  }finally{wav?.fill(0);c.body.fill(0)}
 }
 async publishAudio(owner,box,request,view,spoken){
  const r=await this.check(owner,box,request),receipt=await this.reply.publishPublic(owner,request,view,spoken,true,Date.now());
  if(receipt.audio_required===false)return {...receipt,audio_ready:false};
  let wav;
  try{
   await this.check(owner,box,request,r);await this.budget(r,'tts');
   await this.check(owner,box,request,r);
   wav=await this.config.provider.speak(spoken,r.expires);
   await this.check(owner,box,request,r);
   const ts=Date.now(),nonce=rnd(),digest=await sha(wav);
   const a={request_id:request,spoken_digest:receipt.spoken_digest,ts,nonce,proof:await mac(this.config.worker.key,audioProofText(this.origin,r,receipt.spoken_digest,digest,ts,nonce))};
   must(await this.reply.workerAudio(a,wav,Date.now()));return {...receipt,audio_ready:true}
  }catch{return {...receipt,audio_ready:false}}finally{wav?.fill(0)}
 }
}
