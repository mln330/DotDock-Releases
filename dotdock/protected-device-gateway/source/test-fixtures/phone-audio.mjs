// Captures PCM only. No SpeechRecognition, provider request, transcription or automatic recording.
// An owner-private caller provides an active paired device's one-use audio grant.
const enc=new TextEncoder(), hex=(a)=>Array.from(a,x=>x.toString(16).padStart(2,'0')).join('');
const unhex=(s)=>new Uint8Array(s.match(/../g).map(x=>parseInt(x,16)));
const ishex=(x,n)=>typeof x==='string'&&x.length===n&&/^[a-f0-9]+$/.test(x);
const secure=(g,now,maxLifetime=120000)=>{
 if(!g||Object.keys(g).sort().join(',')!=='box,expires,grant,origin,owner,recipient,scope'||!ishex(g.box,32)||!ishex(g.owner,64)||!ishex(g.scope,32)||!ishex(g.grant,32)||!ishex(g.recipient,130)||!g.recipient.startsWith('04')||!Number.isSafeInteger(g.expires)||g.expires<=now||g.expires-now>maxLifetime)throw Error('grant');
 const u=new URL(g.origin);if(u.protocol!=='https:'||u.origin!==g.origin)throw Error('origin');return g;
};
export function canonicalWav(input,rate){
 if(!(input instanceof Float32Array)||!Number.isSafeInteger(rate)||rate<8000||rate>96000||input.length>rate*10||input.length<rate/10)throw Error('capture bounds');
 const n=Math.floor(input.length*16000/rate);
 if(n<1600||n>160000)throw Error('duration');
 const b=new ArrayBuffer(44+n*2),v=new DataView(b);
 const string=(off,t)=>{for(let i=0;i<t.length;i++)v.setUint8(off+i,t.charCodeAt(i));};
 string(0,'RIFF');v.setUint32(4,b.byteLength-8,true);string(8,'WAVEfmt ');v.setUint32(16,16,true);v.setUint16(20,1,true);v.setUint16(22,1,true);v.setUint32(24,16000,true);v.setUint32(28,32000,true);v.setUint16(32,2,true);v.setUint16(34,16,true);string(36,'data');v.setUint32(40,n*2,true);
 // Box resampling averages source interval, so downsampling attenuates higher frequencies.
 const ratio=rate/16000;
 for(let i=0;i<n;i++){
  const start=i*ratio,end=Math.min(input.length,(i+1)*ratio);
  let sum=0,w=0;
  for(let j=Math.floor(start);j<Math.ceil(end);j++){
   const x=input[j],weight=Math.min(end,j+1)-Math.max(start,j);
   if(!Number.isFinite(x)||weight<=0)throw Error('capture sample');
   sum+=Math.max(-1,Math.min(1,x))*weight;w+=weight;
  }
  const sample=Math.max(-1,Math.min(1,sum/w));v.setInt16(44+i*2,Math.round(sample*(sample<0?32768:32767)),true);
 }
 return new Uint8Array(b);
}
export async function sealPhoneAudio(grant,wav,now=Date.now(),maxLifetime=120000){
 const g=secure(grant,now,maxLifetime);
 if(!(wav instanceof Uint8Array)||wav.length<3244||wav.length>320044||wav.length%2)throw Error('wav bounds');
 const kp=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},false,['deriveBits']);
 const remote=await crypto.subtle.importKey('raw',unhex(g.recipient),{name:'ECDH',namedCurve:'P-256'},false,[]);
 let shared,material;
 try{
  shared=new Uint8Array(await crypto.subtle.deriveBits({name:'ECDH',public:remote},kp.privateKey,256));
  material=await crypto.subtle.importKey('raw',shared,'HKDF',false,['deriveKey']);
  const context=[g.origin,g.scope,g.owner,g.box,g.grant,g.expires].join('\n');
  const key=await crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:unhex(g.grant),info:enc.encode('dotdock/phone-raw/v1\n'+context)},material,{name:'AES-GCM',length:256},false,['encrypt']);
  const iv=crypto.getRandomValues(new Uint8Array(12));
  const epk=new Uint8Array(await crypto.subtle.exportKey('raw',kp.publicKey));
  const aad=enc.encode(['dotdock/phone-raw/v1',context,hex(epk),hex(iv),wav.length].join('\n'));
  const body=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad,tagLength:128},key,wav));
  if(Date.now()>=g.expires)throw Error('expired');
  return {meta:{grant:g.grant,epk:hex(epk),iv:hex(iv),length:wav.length},body};
 }finally{shared?.fill(0);wav.fill(0);}
}
// No network in this helper. On release only, return raw sealed bytes to caller.
export class PhonePcmCapture {
 #stream;#context;#source;#node;#silence;#buffer;#ready=false;#count=0;#rate=0;#generation=0;#held=false;#broken=false;#timer;#limit=false;#onLimit;#prepared;
 constructor(onLimit=()=>{}){if(typeof onLimit!=='function')throw Error('callback');this.#onLimit=onLimit;}
 // Explicit Talk activation can prepare an AudioContext without opening
 // or recording the microphone while the paired device acknowledges Start.
 prepare(){
  if(this.#held||this.#context||this.#stream)return false;
  try{const Context=globalThis.AudioContext||globalThis.webkitAudioContext;if(typeof Context!=='function')return false;this.#context=new Context();this.#prepared=this.#context.resume().then(()=>true,()=>false);return true;}catch{return false;}
 }
 async begin(){
  if(this.#held||this.#stream||(this.#context&&!this.#prepared))throw Error('already recording');
  this.#held=true;this.#ready=false;this.#broken=false;this.#limit=false;this.#count=0;const generation=++this.#generation;
  try{
   // Create/resume inside the explicit pointer/keyboard gesture, before awaiting permission.
   const Context=globalThis.AudioContext||globalThis.webkitAudioContext;
   if(typeof Context!=='function')throw Error('audio context unavailable');
   if(!this.#context)this.#context=new Context();
   const ctx=this.#context;
   const resumed=this.#prepared??ctx.resume().then(()=>true,()=>false);this.#prepared=undefined;
   const stream=await navigator.mediaDevices.getUserMedia({audio:{channelCount:1,echoCancellation:true,noiseSuppression:true},video:false});
   if(generation!==this.#generation||!this.#held){stream.getTracks().forEach(t=>t.stop());return false;}
   this.#stream=stream;this.#rate=ctx.sampleRate;
   if(!Number.isSafeInteger(this.#rate)||this.#rate<8000||this.#rate>96000)throw Error('rate');
   this.#buffer=new Float32Array(this.#rate*10);
   // Prefer AudioWorklet; some mobile/in-app browsers omit it or reject
   // module startup. The compatibility path captures PCM on the main
   // thread only after the same intentional hold and mic permission.
   let worklet=null;
   try{
    if(!ctx.audioWorklet||typeof globalThis.AudioWorkletNode!=='function')throw Error('worklet unavailable');
    await ctx.audioWorklet.addModule('/voice/pcm-worklet.js');
    if(generation!==this.#generation||!this.#held)return false;
    worklet=new AudioWorkletNode(ctx,'dotdock-pcm',{numberOfInputs:1,numberOfOutputs:1,outputChannelCount:[1],channelCount:1});
   }catch{
    if(generation!==this.#generation||!this.#held)return false;
   }
   this.#source=ctx.createMediaStreamSource(stream);
   if(worklet){
    this.#node=worklet;
    worklet.port.onmessage=({data})=>this.#append(data,generation);
   }else{
    if(typeof ctx.createScriptProcessor!=='function')throw Error('PCM capture unavailable');
    const processor=ctx.createScriptProcessor(4096,1,1);
    processor.onaudioprocess=event=>{
     for(let ch=0;ch<event.outputBuffer.numberOfChannels;ch++)event.outputBuffer.getChannelData(ch).fill(0);
     if(generation!==this.#generation||!this.#held||this.#limit||!this.#buffer)return;
     const pcm=event.inputBuffer.getChannelData(0);this.#append(new Float32Array(pcm),generation);
    };
    this.#node=processor;
   }
   // Pull a silent output; never monitor the mic signal.
   this.#silence=ctx.createGain();this.#silence.gain.value=0;
   this.#node.connect(this.#silence);this.#silence.connect(ctx.destination);
   this.#source.connect(this.#node);
   if(!await resumed||generation!==this.#generation||!this.#held||ctx.state!=='running')throw Error('audio context not running');
   this.#ready=true;
   if(this.#count===this.#buffer.length)void this.#stopAtLimit();
   else this.#timer=setTimeout(()=>void this.#stopAtLimit(),10000);
   return true;
  }catch{if(generation===this.#generation)await this.cancel();return false;}
 }
 #append(data,generation){
  if(!(data instanceof Float32Array))return;
  if(generation!==this.#generation||!this.#held||this.#limit||!this.#buffer){data.fill(0);return;}
  const n=Math.min(data.length,this.#buffer.length-this.#count);
  this.#buffer.set(data.subarray(0,n),this.#count);this.#count+=n;data.fill(0);
  if(this.#count===this.#buffer.length&&this.#ready)void this.#stopAtLimit();
 }
 async #stopAtLimit(){
  if(!this.#held||this.#limit||!this.#ready||!this.#buffer)return;
  // Stop the actual microphone at the limit, but preserve only the bounded
  // PCM in memory until the user explicitly releases or cancels. Never send
  // automatically just because time elapsed.
  this.#limit=true;const generation=this.#generation;const closed=this.#cleanup();
  if(generation===this.#generation&&this.#held){try{this.#onLimit();}catch{}}
  await closed;
 }
 async #cleanup(){
  clearTimeout(this.#timer);
  try{this.#stream?.getTracks().forEach(t=>{try{t.stop()}catch{}})}catch{}
  for(const node of [this.#source,this.#node,this.#silence])try{node?.disconnect()}catch{}
  if(this.#node?.port)this.#node.port.onmessage=null;
  if(this.#node&&'onaudioprocess' in this.#node)this.#node.onaudioprocess=null;
  const ctx=this.#context;this.#prepared=undefined;this.#stream=this.#source=this.#node=this.#silence=this.#context=undefined;this.#ready=false;
  if(ctx&&ctx.state!=='closed')await ctx.close().catch(()=>{});
 }
 async cancel(){this.#held=false;++this.#generation;this.#limit=false;this.#broken=true;this.#buffer?.fill(0);this.#buffer=undefined;await this.#cleanup();}
 async release(grant){
  if(!this.#held||this.#broken||(!this.#ready&&!this.#limit)||!this.#buffer||globalThis.location?.origin!==grant?.origin) {await this.cancel();throw Error('capture not ready');}
  if(this.#count<this.#rate/10){await this.cancel();throw Error('no audio frames');}
  this.#held=false;this.#limit=false;++this.#generation;
  let wav;
  try{wav=canonicalWav(this.#buffer.subarray(0,this.#count),this.#rate);}finally{this.#buffer.fill(0);this.#buffer=undefined;await this.#cleanup();}
  return sealPhoneAudio(grant,wav);
 }
}
