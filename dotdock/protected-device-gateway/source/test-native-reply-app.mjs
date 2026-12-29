import assert from 'node:assert/strict';import {DatabaseSync} from 'node:sqlite';import {randomBytes,createHmac,createHash,createDecipheriv} from 'node:crypto';import {readFileSync,readdirSync} from 'node:fs';
import {DurableD1} from './durable-d1.mjs';import {DurableVoice,voiceText,claimText} from './durable-voice.mjs';import {DurableReply,audioProofText,deviceReplyText,deviceStageText,deviceAckText} from './durable-reply.mjs';
import {deviceOffer,derive} from './deps/pairing-ecdh.mjs';import {deviceConfirmationProof} from './deps/site/pairing-crypto.mjs';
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
let event='',allowed=false;const events={isArmed:async b=>b===box,dispatch:async id=>{event=id},permitsContext:async(b,id)=>b===box&&id===event};
const ch=new NativeAudioChannel({db:D1,wrap,origin,voice:v,reply:rep,events,authorizeNativeAudio:async()=>allowed});
const sig=(k,s)=>createHmac('sha256',k).update(s).digest('hex'),nonce=()=>randomBytes(16).toString('hex'),sha=b=>createHash('sha256').update(b).digest('hex');
const fresh=()=>({box,ts:Date.now(),nonce:nonce()});let a=fresh();a.proof=sig(keys.keys.reader,voiceText(origin,owner,box,a.ts,a.nonce));
const x=await v.request(a),r=await v.row(x.request_id,Date.now());
function proof(op,extra={}){const a={...fresh(),request_id:r.request_id,...extra};const arr=op==='upload'?[a.grant,a.epk,a.iv,a.length,a.digest]:[];a.proof=sig(keys.keys.reader,nativeAudioProofText(op,origin,r,a,arr));return a}
const h=createNativeAudioHandler({origin,channel:ch,enabled:true}),disabled=createNativeAudioHandler({origin,channel:ch});
const request=(route,b)=>{const raw=JSON.stringify(b);return new Request(origin+'/durable/device/voice/'+route,{method:'POST',body:raw,headers:{'content-type':'application/json','content-length':String(Buffer.byteLength(raw))}})};
assert.equal((await disabled(request('audio-offer',proof('offer')))).status,403);assert.equal((await h(request('audio-offer',proof('offer')))).status,403);allowed=true;
assert.equal((await h(request('audio-offer',{...proof('offer'),proof:'0'.repeat(64)}))).status,403);
const offer=proof('offer'),response=await h(request('audio-offer',offer));assert.equal(response.status,200);const grant=await response.json();assert.equal(grant.box,box);assert.equal((await h(request('audio-offer',offer))).status,403);
const wav=canonicalWav(new Float32Array(2000).fill(.1),16000),copy=Buffer.from(wav);const sealed=await sealPhoneAudio(grant,wav);
const upload=proof('upload',{...sealed.meta,digest:sha(sealed.body)}),upreq=()=>new Request(origin+'/durable/device/voice/audio-upload',{method:'POST',body:sealed.body,headers:{'content-type':'application/octet-stream','content-length':String(sealed.body.length),'x-dd-native-audio':JSON.stringify(upload)}});
const up=await h(upreq());assert.equal(up.status,202);assert.equal(event,x.request_id);assert.equal((await h(upreq())).status,403);
const statusReq=(ts=Date.now(),target=r)=>{const a={box,target_unused:0,request_id:target.request_id,ts,nonce:nonce()};delete a.target_unused;a.proof=sig(keys.keys.reader,deviceReplyText(origin,target,a.ts,a.nonce));return a;};
async function stage(expected, req=statusReq()){
 const got=await rep.devicePoll(req,req.ts);assert.equal(got.status,202);
 const body=JSON.parse(got.body);assert.deepEqual(Object.keys(body),['stage','proof']);assert.equal(body.stage,expected);assert.equal(body.proof,sig(keys.keys.reader,deviceStageText(origin,r,req.ts,req.nonce,expected)));
 return req;
}
const queued=await stage('queued');await assert.rejects(()=>rep.devicePoll(queued,queued.ts));
await assert.rejects(()=>rep.devicePoll({...statusReq(),proof:'0'.repeat(64)}));
await assert.rejects(()=>rep.devicePoll({...statusReq(),box:'0'.repeat(32)}));
await assert.rejects(()=>rep.devicePoll({...statusReq(),request_id:'0'.repeat(32)}));
await assert.rejects(()=>rep.devicePoll(statusReq(r.expires),r.expires));
db.prepare("UPDATE durable_event_outbox SET state='failed' WHERE request_id=?").run(r.request_id);
await stage('failed');db.prepare("UPDATE durable_event_outbox SET state='delivered' WHERE request_id=?").run(r.request_id);
await stage('queued');
db.prepare("UPDATE durable_event_subscription SET state='revoked' WHERE box=?").run(box);
await assert.rejects(()=>rep.devicePoll(statusReq()));
db.prepare("UPDATE durable_event_subscription SET state='armed' WHERE box=?").run(box);
const q={request_id:r.request_id,ts:Date.now(),nonce:nonce()};q.proof=sig(Buffer.from(worker.key,'hex'),claimText(origin,r,q.ts,q.nonce));const claim=await v.claim(q);
const processing=await stage('processing');await assert.rejects(()=>rep.devicePoll(processing,processing.ts));
const remote=await crypto.subtle.importKey('raw',Buffer.from(claim.meta.epk,'hex'),{name:'ECDH',namedCurve:'P-256'},false,[]),shared=await crypto.subtle.deriveBits({name:'ECDH',public:remote},kp.privateKey,256),baseKey=await crypto.subtle.importKey('raw',shared,'HKDF',false,['deriveKey']);
const context=[origin,r.scope,r.owner,r.box,r.grant_id,r.expires].join('\n'),enc=new TextEncoder();
const ak=await crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:Buffer.from(r.grant_id,'hex'),info:enc.encode('dotdock/phone-raw/v1\n'+context)},baseKey,{name:'AES-GCM',length:256},false,['decrypt']);
assert.deepEqual(Buffer.from(await crypto.subtle.decrypt({name:'AES-GCM',iv:Buffer.from(claim.meta.iv,'hex'),additionalData:enc.encode(['dotdock/phone-raw/v1',context,claim.meta.epk,claim.meta.iv,claim.meta.length].join('\n'))},ak,claim.body)),copy);
const view={version:2,view_id:'voice-'+r.request_id,title:'Synthetic native answer',nodes:[{type:'hero',icon:'check',label:'Synthetic',value:'Test',detail:'Fixture'}]},printed=await rep.publishSynthetic(owner,r.request_id,view,'Synthetic test');
const ready=await rep.devicePoll(statusReq());assert.equal(ready.status,200);assert.equal(ready.body,db.prepare('SELECT wire FROM durable_voice_reply WHERE request_id=?').get(r.request_id).wire);
// The view is physically rendered and ACKed before audio synthesis/read.
assert.equal((await h(request('audio-playback-v2',proof('playback-poll')))).status,403);
const va={...fresh(),request_id:r.request_id,seq:printed.seq};va.proof=sig(keys.keys.reader,deviceAckText(origin,r,va.seq,va.ts,va.nonce));
assert.deepEqual(await rep.deviceAck(va),{acked:true,seq:printed.seq});
assert.equal(db.prepare('SELECT wire FROM durable_voice_reply WHERE request_id=?').get(r.request_id).wire,'');
assert.equal(db.prepare('SELECT state FROM durable_voice WHERE request_id=?').get(r.request_id).state,'claimed');
const poll=()=>proof('playback-poll');
const status=async(a,stage)=>{const pp=await h(request('audio-playback-v2',a));assert.equal(pp.status,202);const b=await pp.json();assert.deepEqual(b,{audio:stage,proof:sig(keys.keys.reader,nativeAudioProofText('playback-stage',origin,r,a,[stage]))});};
const waiting=poll();await status(waiting,'waiting');assert.equal((await h(request('audio-playback-v2',waiting))).status,403);
assert.equal((await h(request('audio-playback-v2',proof('playback')))).status,403);
assert.equal((await h(request('audio-playback-v2',{...poll(),proof:'0'.repeat(64)}))).status,403);
const t={request_id:r.request_id,spoken_digest:printed.spoken_digest,ts:Date.now(),nonce:nonce()};t.proof=sig(Buffer.from(worker.key,'hex'),audioProofText(origin,r,t.spoken_digest,sha(copy),t.ts,t.nonce));
assert(await rep.workerAudio(t,new Uint8Array(copy)));
// Race after the initial event permission check, before ready→consumed
// CAS. Exact subscription revocation must leave audio unconsumed.
const permission=events.permitsContext;
events.permitsContext=async(b,id)=>{assert(b===box&&id===r.request_id);db.prepare("UPDATE durable_event_subscription SET state='revoked' WHERE box=?").run(box);return true};
assert.equal((await h(request('audio-playback-v2',poll()))).status,403);
assert.equal(db.prepare("SELECT audio_state FROM durable_voice_reply WHERE request_id=?").get(r.request_id).audio_state,'ready');
events.permitsContext=permission;db.prepare("UPDATE durable_event_subscription SET state='armed' WHERE box=?").run(box);
const rq=poll();const got=await h(request('audio-playback-v2',rq));assert.equal(got.status,200);assert.equal(got.headers.get('content-type'),'application/octet-stream');const wire=Buffer.from(await got.arrayBuffer());assert.equal(wire.length,copy.length+28);
const aes=createDecipheriv('aes-256-gcm',keys.keys.status,wire.subarray(0,12));aes.setAAD(Buffer.from(['dotdock/native-audio/playback/v1',origin,owner,box,r.request_id,r.expires,rq.nonce,copy.length].join('\n')));aes.setAuthTag(wire.subarray(wire.length-16));assert.deepEqual(Buffer.concat([aes.update(wire.subarray(12,wire.length-16)),aes.final()]),copy);
assert.equal((await h(request('audio-playback-v2',rq))).status,403);await status(poll(),'unavailable');assert.equal((await h(request('audio-playback',proof('playback')))).status,403);
assert.equal(db.prepare('SELECT state FROM durable_voice WHERE request_id=?').get(r.request_id).state,'complete');
assert.equal(db.prepare('SELECT cipher FROM durable_voice WHERE request_id=?').get(r.request_id).cipher,'');assert.equal(db.prepare('SELECT audio_cipher FROM durable_voice_reply WHERE request_id=?').get(r.request_id).audio_cipher,'');
await v.cancel(owner,r.request_id);await assert.rejects(()=>rep.devicePoll(statusReq()));
console.log('PASS early view ACK then exact signed waiting status, ready one-use GCM playback, consumed unavailable; queued/processing/failed, exact signed nonce and expiry, wrong request/box/proof, revoke and normal reply; native audio HTTP contract: device-authenticated one-use raw capture, real worker ECDH/AES decrypt, exact native response encryption, replay/privacy/erase checks; synthetic audio fixture only.');
