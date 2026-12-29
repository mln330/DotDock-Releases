import assert from 'node:assert/strict';import {DatabaseSync} from 'node:sqlite';import {randomBytes,createHmac,createHash,createDecipheriv} from 'node:crypto';import {readFileSync,readdirSync} from 'node:fs';
import {DurableD1} from './durable-d1.mjs';import {DurableVoice,voiceText,claimText} from './durable-voice.mjs';import {DurableReply,audioProofText} from './durable-reply.mjs';
import {deviceOffer,derive} from './deps/pairing-ecdh.mjs';import {deviceConfirmationProof} from './deps/site/pairing-crypto.mjs';
import {SiteSpeechChannel} from './site-speech-channel.mjs';import {OpenAISpeech,validSpeechWav,siteSpeechConfig} from './openai-speech.mjs';
import {NativeAudioChannel,nativeAudioProofText} from './native-audio-channel.mjs';import {createNativeAudioHandler} from './native-audio-handler.mjs';import {canonicalWav,sealPhoneAudio} from './test-fixtures/phone-audio.mjs';
const db=new DatabaseSync(':memory:');for(const f of readdirSync('drizzle').sort())db.exec(readFileSync('drizzle/'+f,'utf8'));
function run(x){const s=db.prepare(x.sql),before=Number(db.prepare('SELECT total_changes() AS n').get().n);if(/^\s*SELECT/i.test(x.sql)||/\bRETURNING\b/i.test(x.sql)){const results=s.all(...x.args);return {results,meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}s.run(...x.args);return {meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}
const D1={prepare(sql){return{bind(...args){return{sql,args,first:async()=>db.prepare(sql).get(...args),run:async()=>run({sql,args})}}}},batch:async stmts=>{db.exec('BEGIN IMMEDIATE');try{const r=stmts.map(run);db.exec('COMMIT');return r}catch(e){db.exec('ROLLBACK');throw e}}};
const origin='https://fixture-protected.chatgpt.site',wrap=randomBytes(32).toString('hex'),owner=randomBytes(32).toString('hex'),link=new DurableD1(D1,wrap),kp=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},true,['deriveBits']);
const worker={keyId:randomBytes(16).toString('hex'),key:randomBytes(32).toString('hex'),recipient:Buffer.from(await crypto.subtle.exportKey('raw',kp.publicKey)).toString('hex')};
const d=deviceOffer(),box=d.qr.pairId,now=Date.now(),p=await link.begin(d.qr,owner,now),keys=derive(d.privateKey,'device',d.qr,p.response);
await link.ownerAccept(box,owner,p.code,now+1);await link.deviceAccept(box,await deviceConfirmationProof(keys.keys.reader.toString('hex'),box,keys.transcriptHash,keys.sas),now+2);
const v=new DurableVoice(D1,wrap,origin,worker),rep=new DurableReply(D1,wrap,origin,worker);
db.prepare("INSERT INTO durable_event_subscription(box,owner,revision,subscription_id,expires,state,wrapped) SELECT box,owner,revision,'fixture',?,'armed','fixture-only' FROM durable_link WHERE box=?").run(Date.now()+600000,box);
let event='',allowed=false;const events={isArmed:async b=>b===box,dispatch:async id=>{event=id;db.prepare("UPDATE durable_event_outbox SET state='delivered' WHERE request_id=?").run(id)}};
const ch=new NativeAudioChannel({db:D1,wrap,origin,voice:v,reply:rep,events,authorizeNativeAudio:async()=>allowed});
const sig=(k,s)=>createHmac('sha256',k).update(s).digest('hex'),nonce=()=>randomBytes(16).toString('hex'),sha=b=>createHash('sha256').update(b).digest('hex');
const fresh=()=>({box,ts:Date.now(),nonce:nonce()});let a=fresh();a.proof=sig(keys.keys.reader,voiceText(origin,owner,box,a.ts,a.nonce));
const x=await v.request(a),r=await v.row(x.request_id,Date.now());
function proof(op,extra={}){const a={...fresh(),request_id:r.request_id,...extra};const arr=op==='upload'?[a.grant,a.epk,a.iv,a.length,a.digest]:[];a.proof=sig(keys.keys.reader,nativeAudioProofText(op,origin,r,a,arr));return a}

const mockApiCalls=[];
const pcm=new Uint8Array(6000).fill(8),spoken='Paris is the capital of France.';
class FakeWS extends EventTarget{
 count=0;closed=false;
 emit(v){this.dispatchEvent(new MessageEvent('message',{data:JSON.stringify(v)}))}
 accept(){queueMicrotask(()=>this.emit({type:'session.created'}))}
 send(raw){const x=JSON.parse(raw);assert.equal(++this.count,1);assert.equal(x.type,'response.create');assert.equal(x.response.input[0].content[0].text,spoken);
 queueMicrotask(()=>{this.emit({type:'response.created',response:{id:'mock-response'}});this.emit({type:'response.output_audio.delta',response_id:'mock-response',delta:Buffer.from(pcm).toString('base64')});this.emit({type:'response.output_audio_transcript.done',response_id:'mock-response',transcript:spoken});this.emit({type:'response.done',response:{id:'mock-response',status:'completed'}})})}
 close(){this.closed=true;}
}
const apiKey='synthetic-placeholder-not-live-key';
const provider=new OpenAISpeech({key:apiKey,providerFetch:async(url,opts)=>{
 mockApiCalls.push(url);assert.equal(opts.headers.Authorization,'Bearer '+apiKey);assert.equal(opts.redirect,'error');
 if(url.endsWith('/transcriptions')){assert.equal(opts.body.get('model'),'gpt-transcribe');assert(validSpeechWav(new Uint8Array(await opts.body.get('file').arrayBuffer())));return new Response(JSON.stringify({text:'What is the capital of France?'}),{status:200,headers:{'content-type':'application/json'}})}
 assert(url==='https://api.openai.com/v1/realtime?model=gpt-realtime-2.1-mini');assert.equal(opts.headers.Upgrade,'websocket');return {status:101,url,redirected:false,webSocket:new FakeWS()}
}});
allowed=true;const grant=await ch.offer(proof('offer')),wav=canonicalWav(new Float32Array(2000).fill(.1),16000),sealed=await sealPhoneAudio(grant,wav);
const reserved=await ch.reserve(proof('upload',{...sealed.meta,digest:sha(sealed.body)}));await ch.upload(reserved,sealed.body);assert.equal(event,r.request_id);
let active=true;events.permitsClaim=async (b,id)=>active&&b===box&&id===event;events.permitsContext=events.permitsClaim;
const site=new SiteSpeechChannel({db:D1,origin,voice:v,reply:rep,events,config:{worker,privateKey:kp.privateKey,provider,limit:2},authorize:async row=>active&&row.box===box&&row.owner===owner});
await assert.rejects(()=>site.claim('0'.repeat(64),box,event));assert.equal(mockApiCalls.length,0);
const result=await site.claim(owner,box,event);assert.equal(result.text,'What is the capital of France?');assert.equal(mockApiCalls.length,1);
await assert.rejects(()=>site.claim(owner,box,event));assert.equal(mockApiCalls.length,1);
assert.equal(db.prepare('SELECT cipher FROM durable_voice WHERE request_id=?').get(event).cipher,'');
const view={title:'Answer',nodes:[{type:'hero',icon:'check',label:'Capital of France',value:'Paris',detail:'Paris is the capital of France.'}]};
const published=await site.publishAudio(owner,box,event,view,spoken);assert.equal(published.audio_ready,true);assert.equal(mockApiCalls.length,2);
await assert.rejects(()=>site.publishAudio(owner,box,event,view,spoken));assert.equal(mockApiCalls.length,2);
assert.equal(db.prepare('SELECT COUNT(*) n FROM durable_openai_audio_budget').get().n,2);
const audio=await rep.playback(owner,event);assert(validSpeechWav(audio));assert.equal(audio.length,4044);audio.fill(0);await assert.rejects(()=>rep.playback(owner,event));
console.log('PASS synthetic Site direct ASR + exact generated TTS, one-use event/auth, capture erased, two-call budget, encrypted playback and consumption');
const jwk=JSON.stringify(await crypto.subtle.exportKey('jwk',kp.privateKey));
const env={DD_SPEECH_PROVIDER:'openai',DD_OPENAI_SPEECH_CONSENT_DIGEST:'a'.repeat(64),DD_SITE_AUDIO_ID:worker.keyId,DD_SITE_AUDIO_KEY:worker.key,DD_SITE_AUDIO_RECIPIENT:worker.recipient,DD_SITE_AUDIO_PRIVATE_JWK:jwk,OPENAI_API_KEY:apiKey,DD_OPENAI_DAILY_CALL_LIMIT:'2'};
assert(await siteSpeechConfig(env));assert.equal(await siteSpeechConfig({...env,DD_SPEECH_PROVIDER:'worker'}),null);assert.equal(await siteSpeechConfig({...env,DD_OPENAI_SPEECH_CONSENT_DIGEST:''}),null);assert.equal(await siteSpeechConfig({...env,DD_WORKER_ID:worker.keyId}),null);assert.equal(await siteSpeechConfig({...env,OPENAI_API_KEY:''}),null);
console.log('PASS explicit consent, separate identity, no key/default rejects');
async function freshCapture(){
 const a=fresh();a.proof=sig(keys.keys.reader,voiceText(origin,owner,box,a.ts,a.nonce));
 const req=await v.request(a),row=await v.row(req.request_id,Date.now());
 function sign(op,extra={}){const a={...fresh(),request_id:row.request_id,...extra};a.proof=sig(keys.keys.reader,nativeAudioProofText(op,origin,row,a,op==='upload'?[a.grant,a.epk,a.iv,a.length,a.digest]:[]));return a}
 const g=await ch.offer(sign('offer')),cipher=await sealPhoneAudio(g,canonicalWav(new Float32Array(2000).fill(.1),16000));
 await ch.upload(await ch.reserve(sign('upload',{...cipher.meta,digest:sha(cipher.body)})),cipher.body);return req.request_id
}
await v.finishSyntheticFixture(owner,event);
const capped=await freshCapture();await assert.rejects(()=>site.claim(owner,box,capped));assert.equal(mockApiCalls.length,2);await v.finishSyntheticFixture(owner,capped);
site.config.limit=20;
const revoked=await freshCapture(),normalTranscribe=provider.transcribe.bind(provider);
provider.transcribe=async(...args)=>{const x=await normalTranscribe(...args);active=false;return x};
await assert.rejects(()=>site.claim(owner,box,revoked));assert.equal(mockApiCalls.length,3);
active=true;provider.transcribe=normalTranscribe;await v.finishSyntheticFixture(owner,revoked);
const mismatch=await freshCapture();await site.claim(owner,box,mismatch);
const mismatchProvider=new OpenAISpeech({key:apiKey,providerFetch:async()=>({status:101,webSocket:new class extends FakeWS{emit(v){if(v.type==='response.output_audio_transcript.done')v.transcript='London';super.emit(v)}}()})});
site.config.provider=mismatchProvider;
const bad=await site.publishAudio(owner,box,mismatch,view,spoken);assert.equal(bad.audio_ready,false);
assert.equal(db.prepare('SELECT audio_cipher FROM durable_voice_reply WHERE request_id=?').get(mismatch).audio_cipher,'');await assert.rejects(()=>rep.playback(owner,mismatch));
console.log('PASS atomic quota cap, revoke after ASR, mismatched generated speech rejected (no playback)');

await v.finishSyntheticFixture(owner,mismatch);
site.config.provider=provider;
const visual=await freshCapture();await site.claim(owner,box,visual);
const priorCalls=mockApiCalls.length;site.reply=new DurableReply(D1,wrap,origin,worker,false);
const visualReceipt=await site.publishAudio(owner,box,visual,view,spoken);
assert.equal(visualReceipt.audio_required,false);assert.equal(visualReceipt.audio_ready,false);assert.equal(visualReceipt.spoken_digest,'');
assert.equal(mockApiCalls.length,priorCalls);
assert.deepEqual({...db.prepare('SELECT audio_state,spoken_digest,audio_cipher,device_delivered FROM durable_voice_reply WHERE request_id=?').get(visual)},{audio_state:'consumed',spoken_digest:'',audio_cipher:'',device_delivered:0});
console.log('PASS API-mode visual only: actual claim/ASR unchanged, zero additional provider/TTS calls');
