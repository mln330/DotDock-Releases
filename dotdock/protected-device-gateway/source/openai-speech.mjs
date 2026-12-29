// Optional, explicitly configured Site-side speech adapter. Never logs inputs,
// outputs, provider errors, or credentials. No retries, external URLs, tools,
// model substitution, or agent access. All content held only in request memory.
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true}),must=v=>{if(!v)throw Error('denied')};
const STT='https://api.openai.com/v1/audio/transcriptions',TTS='https://api.openai.com/v1/realtime?model=gpt-realtime-2.1-mini';
const hex=(v,n)=>typeof v==='string'&&v.length===n&&/^[a-f0-9]+$/.test(v);
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const from64=s=>Uint8Array.from(atob(s),c=>c.charCodeAt(0));
const norm=s=>s.normalize('NFC').trim().replace(/\s+/gu,' ');
const safeText=(s,n)=>typeof s==='string'&&s.trim()&&E.encode(s).length<=n&&!/[\x00-\x1f\x7f]/u.test(s);
export function validSpeechWav(b){
 if(!(b instanceof Uint8Array)||b.length<3244||b.length>320044||b.length%2)return false;
 const x=new DataView(b.buffer,b.byteOffset,b.byteLength),s=(i,n)=>String.fromCharCode(...b.subarray(i,i+n));
 return s(0,4)==='RIFF'&&s(8,8)==='WAVEfmt '&&s(36,4)==='data'&&x.getUint32(4,true)===b.length-8&&x.getUint32(16,true)===16&&x.getUint16(20,true)===1&&x.getUint16(22,true)===1&&x.getUint32(24,true)===16000&&x.getUint32(28,true)===32000&&x.getUint16(32,true)===2&&x.getUint16(34,true)===16&&x.getUint32(40,true)===b.length-44
}
// Area average over fractional 3:2 sample windows (24→16 kHz). Output is
// canonical 16-bit mono PCM WAV; short/oversize/partial data rejected.
export function pcm24toWav16(b){
 must(b instanceof Uint8Array&&b.length>=4800&&b.length<=480000&&b.length%2===0);
 const count=Math.floor(b.length/2*2/3),o=new Uint8Array(44+2*count),w=new DataView(o.buffer),r=new DataView(b.buffer,b.byteOffset,b.byteLength);
 const ascii=(n,s)=>{for(let i=0;i<s.length;i++)o[n+i]=s.charCodeAt(i)};
 ascii(0,'RIFF');w.setUint32(4,o.length-8,true);ascii(8,'WAVEfmt ');w.setUint32(16,16,true);w.setUint16(20,1,true);w.setUint16(22,1,true);w.setUint32(24,16000,true);w.setUint32(28,32000,true);w.setUint16(32,2,true);w.setUint16(34,16,true);ascii(36,'data');w.setUint32(40,o.length-44,true);
 for(let i=0;i<count;i++){const n=Math.floor(i*1.5),a=r.getInt16(n*2,true),c=r.getInt16((n+1)*2,true);w.setInt16(44+i*2,Math.round(i%2?(a+2*c)/3:(2*a+c)/3),true)}
 must(validSpeechWav(o));return o
}
async function limit(p,deadline,abort){
 const ms=Math.max(0,Math.min(20000,deadline-Date.now()));must(ms>0);let timer;
 try{return await Promise.race([p,new Promise((_,reject)=>{timer=setTimeout(()=>{abort?.();reject(Error('denied'))},ms)})])}finally{clearTimeout(timer)}
}
async function boundedJSON(r,deadline,abort){
 must(r.status===200&&!r.redirected&&(!r.url||r.url===STT)&&(r.headers.get('content-type')||'').split(';')[0]==='application/json'&&r.body);
 const rd=r.body.getReader(),b=new Uint8Array(8192);let n=0;
 try{for(;;){const q=await limit(rd.read(),deadline,abort);if(q.done)break;must(q.value instanceof Uint8Array&&q.value.length>0&&n+q.value.length<=b.length);b.set(q.value,n);n+=q.value.length;q.value.fill(0)}return JSON.parse(D.decode(b.subarray(0,n)))}finally{b.fill(0);try{void rd.cancel().catch(()=>{})}catch{}try{rd.releaseLock()}catch{}}
}
export class OpenAISpeech{
 constructor({key,providerFetch=globalThis.fetch}){must(typeof key==='string'&&key.length>=20&&key.length<=512&&!/\s/.test(key)&&typeof providerFetch==='function');this.key=key;this.providerFetch=providerFetch}
 async transcribe(wav,expires){
  must(validSpeechWav(wav));const deadline=Math.min(expires,Date.now()+20000),ac=new AbortController();must(deadline>Date.now());
  // FormData creates an internal ephemeral copy; no disk, log or transcript cache.
  const f=new FormData();f.append('model','gpt-transcribe');f.append('file',new Blob([wav],{type:'audio/wav'}),'capture.wav');
  try{const r=await limit(this.providerFetch(STT,{method:'POST',body:f,headers:{Authorization:'Bearer '+this.key},signal:ac.signal,redirect:'error'}),deadline,()=>ac.abort());
   const result=await boundedJSON(r,deadline,()=>ac.abort());must(Date.now()<deadline&&typeof result.text==='string');const t=result.text.trim();must(!t||safeText(t,500));return t||null
  }finally{ac.abort()}
 }
 async speak(text,expires){
  must(safeText(text,160));const deadline=Math.min(expires,Date.now()+20000),ac=new AbortController();must(deadline>Date.now());
  let ws;
  try{const r=await limit(this.providerFetch(TTS,{method:'GET',headers:{Authorization:'Bearer '+this.key,Upgrade:'websocket'},signal:ac.signal,redirect:'error'}),deadline,()=>ac.abort());
   must(r.status===101&&!r.redirected&&(!r.url||r.url===TTS)&&r.webSocket);ws=r.webSocket;
   // Bounded one-shot speech-only response. Require actual generated transcript
   // equal to the published script, never let a second model answer questions.
   const audio=await limit(new Promise((resolve,reject)=>{
    const b=new Uint8Array(480000);let n=0,transcript=null,response=null,started=false,done=false;
    const finish=(ok)=>{if(done)return;done=true;try{if(ok){must(n%2===0&&transcript!==null&&norm(transcript)===norm(text));resolve(pcm24toWav16(b.subarray(0,n)))}else reject(Error('denied'))}catch{reject(Error('denied'))}finally{b.fill(0)}};
    ws.addEventListener('close',()=>finish(false));ws.addEventListener('error',()=>finish(false));ac.signal.addEventListener('abort',()=>finish(false),{once:true});
    ws.addEventListener('message',event=>{try{
     if(done)return;must(typeof event.data==='string'&&event.data.length<=700000&&Date.now()<deadline);const v=JSON.parse(event.data);
     if(v.type==='session.created'){must(!started);started=true;ws.send(JSON.stringify({type:'response.create',response:{output_modalities:['audio'],audio:{output:{format:{type:'audio/pcm',rate:24000},voice:'marin'}},instructions:'Read the supplied text aloud exactly as written. Do not add, modify, omit or answer anything.',input:[{type:'message',role:'user',content:[{type:'input_text',text}]}],max_output_tokens:512}}))}
     else if(v.type==='response.created'){must(started&&!response&&typeof v.response?.id==='string');response=v.response.id}
     else if(v.type==='response.output_audio.delta'){must(response&&v.response_id===response&&typeof v.delta==='string'&&v.delta.length<=640000);const x=from64(v.delta);try{must(x.length>0&&n+x.length<=b.length);b.set(x,n);n+=x.length}finally{x.fill(0)}}
     else if(v.type==='response.output_audio_transcript.done'){must(response&&v.response_id===response&&transcript===null&&safeText(v.transcript,320));transcript=v.transcript}
     else if(v.type==='response.done'){must(response&&v.response?.id===response&&v.response?.status==='completed');finish(true)}
     else if(v.type==='error'||v.type?.includes('function_call'))finish(false)
    }catch{finish(false)}});ws.accept()
   }),deadline,()=>ac.abort());
   if(Date.now()>=deadline){audio.fill(0);throw Error('denied')}return audio
  }finally{ac.abort();if(ws)try{ws.close(1000)}catch{}}
 }
}
// Separate host consent, separately generated key id/recipient, explicit
// daily provider-call limit. Default existing worker, no silent paid fallback.
export async function siteSpeechConfig(env){
 if(env.DD_SPEECH_PROVIDER!=='openai')return null;
 const limit=Number(env.DD_OPENAI_DAILY_CALL_LIMIT);
 try{must(hex(env.DD_OPENAI_SPEECH_CONSENT_DIGEST,64)&&env.DD_OPENAI_SPEECH_CONSENT_DIGEST!==env.DD_WORK_CONSENT_DIGEST&&env.DD_OPENAI_SPEECH_CONSENT_DIGEST!==env.DD_DASHBOARD_CONSENT_DIGEST&&hex(env.DD_SITE_AUDIO_ID,32)&&hex(env.DD_SITE_AUDIO_KEY,64)&&hex(env.DD_SITE_AUDIO_RECIPIENT,130)&&env.DD_SITE_AUDIO_RECIPIENT.startsWith('04')&&env.DD_SITE_AUDIO_ID!==env.DD_WORKER_ID&&env.DD_SITE_AUDIO_KEY!==env.DD_WORKER_KEY&&env.DD_SITE_AUDIO_RECIPIENT!==env.DD_WORKER_RECIPIENT&&Number.isSafeInteger(limit)&&limit>=2&&limit<=200&&String(limit)===env.DD_OPENAI_DAILY_CALL_LIMIT);
  must(typeof env.DD_SITE_AUDIO_PRIVATE_JWK==='string'&&env.DD_SITE_AUDIO_PRIVATE_JWK.length<1024);
  const jwk=JSON.parse(env.DD_SITE_AUDIO_PRIVATE_JWK);must(jwk.kty==='EC'&&jwk.crv==='P-256'&&typeof jwk.d==='string');
  const privateKey=await crypto.subtle.importKey('jwk',jwk,{name:'ECDH',namedCurve:'P-256'},false,['deriveBits']);
  const pub=await crypto.subtle.importKey('jwk',{kty:'EC',crv:'P-256',x:jwk.x,y:jwk.y,ext:true},{name:'ECDH',namedCurve:'P-256'},true,[]);
  must(hx(await crypto.subtle.exportKey('raw',pub))===env.DD_SITE_AUDIO_RECIPIENT);
  return {worker:{keyId:env.DD_SITE_AUDIO_ID,key:env.DD_SITE_AUDIO_KEY,recipient:env.DD_SITE_AUDIO_RECIPIENT},privateKey,provider:new OpenAISpeech({key:env.OPENAI_API_KEY}),limit}
 }catch{return null}
}
