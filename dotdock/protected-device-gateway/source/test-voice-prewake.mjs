import assert from 'node:assert/strict';import {DatabaseSync} from 'node:sqlite';import {randomBytes,createHmac,createHash,createDecipheriv} from 'node:crypto';import {readFileSync,readdirSync} from 'node:fs';
import {DurableD1} from './durable-d1.mjs';import {DurableVoice,voiceText,intentText,intentTextV2,workerWaitText,claimText} from './durable-voice.mjs';import {DurableReply,audioProofText,deviceReplyText,deviceStageText} from './durable-reply.mjs';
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

import {DurableEvents} from './durable-events.mjs';
const callback='https://connectors.api.openai.com/test-fixture';
const deliveries=[];
const events=new DurableEvents({db:D1,origin,wrap,providerFetch:async(url,opts)=>{
 assert.equal(url,callback);const x=JSON.parse(new TextDecoder().decode(opts.body));
 if(x.type==='verification')return Response.json({challenge:x.challenge});
 deliveries.push(x);return new Response(null,{status:204});
}});
await events.subscribe(owner,box,{mode:'webhook',url:callback,secret:'whsec_'+randomBytes(32).toString('base64')});
const ch=new NativeAudioChannel({db:D1,wrap,origin,voice:v,reply:rep,events,authorizeNativeAudio:async()=>true});
const sig=(k,s)=>createHmac('sha256',k).update(s).digest('hex'),nonce=()=>randomBytes(16).toString('hex'),sha=b=>createHash('sha256').update(b).digest('hex');
const fresh=()=>({box,ts:Date.now(),nonce:nonce()});
async function start(early){
 const a=fresh();a.proof=sig(keys.keys.reader,(early?intentText:voiceText)(origin,owner,box,a.ts,a.nonce));
 const x=await v.request(a,Date.now(),false,early);
 if(early)await events.dispatch(x.request_id);
 await assert.rejects(()=>v.request(a,Date.now(),false,early));
 return await v.row(x.request_id,Date.now());
}
function proof(r,op,extra={}){const a={...fresh(),request_id:r.request_id,...extra};const arr=op==='upload'?[a.grant,a.epk,a.iv,a.length,a.digest]:[];a.proof=sig(keys.keys.reader,nativeAudioProofText(op,origin,r,a,arr));return a}
function waitProof(r, target=box){const a={box:target,request_id:r.request_id,ts:Date.now(),nonce:nonce()};a.proof=sig(Buffer.from(worker.key,'hex'),workerWaitText(origin,a.box,a.request_id,a.ts,a.nonce));return a;}
function claimProof(r){const a={request_id:r.request_id,ts:Date.now(),nonce:nonce()};a.proof=sig(Buffer.from(worker.key,'hex'),claimText(origin,r,a.ts,a.nonce));return a;}
async function reserveCapture(r){
 const grant=await ch.offer(proof(r,'offer'));
 const sealed=await sealPhoneAudio(grant,canonicalWav(new Float32Array(2000).fill(.1),16000),Date.now(),r.expires-r.issued);
 const reservation=await ch.reserve(proof(r,'upload',{...sealed.meta,digest:sha(sealed.body)}));
 return {reservation,body:sealed.body};
}
async function capture(r){const x=await reserveCapture(r);return ch.upload(x.reservation,x.body)}
let r=await start(true);
assert.equal(deliveries.length,1);assert.deepEqual(deliveries[0].data,{box,request_id:r.request_id});assert.equal(deliveries[0].name,'dotdock.voice_ready');
assert.equal(await events.permitsClaim(box,r.request_id),false);await assert.rejects(()=>v.claim(claimProof(r)));
await assert.rejects(()=>events.dispatch(r.request_id));
await assert.rejects(()=>v.workerWait({...waitProof(r),proof:'0'.repeat(64)},events,undefined,Date.now(),20));
await assert.rejects(()=>v.workerWait(waitProof(r,'0'.repeat(32)),events,undefined,Date.now(),20));
const wake=Date.now(),wp=waitProof(r);
const pending=v.workerWait(wp,events,undefined,Date.now(),1800);
await new Promise(resolve=>setTimeout(resolve,600));
assert.equal((await capture(r)).wake,'queued');assert.equal(deliveries.length,1);
assert.deepEqual(await pending,{state:'ready'});assert(Date.now()-wake>=600&&Date.now()-wake<1800);
await assert.rejects(()=>v.workerWait(wp,events,undefined,Date.now(),20));
assert(await events.permitsClaim(box,r.request_id));const c=await v.claim(claimProof(r));assert.equal(c.request_id,r.request_id);await assert.rejects(()=>v.claim(claimProof(r)));
await ch.cancel(proof(r,'cancel'));await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));
r=await start(false);assert.equal(deliveries.length,2-1);await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));
await capture(r);assert.equal(deliveries.length,2);assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),20),{state:'ready'});
await ch.cancel(proof(r,'cancel'));
r=await start(true);assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),20),{state:'waiting'});assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),20),{state:'waiting'});assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),20),{state:'timed_out'});
assert.equal((await events.prewakeState(r.request_id)).state,'failed');
await assert.rejects(()=>capture(r));
assert.equal((await v.row(r.request_id,Date.now())).cipher,'');
assert(!await events.permitsClaim(box,r.request_id));
await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));await ch.cancel(proof(r,'cancel'));
r=await start(true);const cancelled=v.workerWait(waitProof(r),events,undefined,Date.now(),1800);
await new Promise(resolve=>setTimeout(resolve,100));await ch.cancel(proof(r,'cancel'));await assert.rejects(()=>cancelled);await assert.rejects(()=>capture(r));
await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));
r=await start(true);const ac=new AbortController();const pendingAbort=v.workerWait(waitProof(r),events,ac.signal,Date.now(),1800);setTimeout(()=>ac.abort(),100);await assert.rejects(()=>pendingAbort);await ch.cancel(proof(r,'cancel'));
r=await start(true);
db.prepare("UPDATE durable_event_subscription SET state='revoked' WHERE box=?").run(box);
await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));
assert(!await events.permitsClaim(box,r.request_id));
db.prepare("UPDATE durable_event_subscription SET state='armed' WHERE box=?").run(box);await ch.cancel(proof(r,'cancel'));
r=await start(true);db.prepare("UPDATE durable_voice SET expires=? WHERE request_id=?").run(Date.now()-1,r.request_id);await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));assert(!await events.permitsClaim(box,r.request_id));

// SQL deadline race: reserve before the deadline, then finish upload at
// exact DB boundary while a stale HTTP time is passed. CAS must reject.
r=await start(true);const staged=await reserveCapture(r),stale=Date.now();
db.prepare("UPDATE durable_event_outbox SET wait_started=(CAST(strftime('%s','now') AS INTEGER)*1000+CAST(substr(strftime('%f','now'),4,3) AS INTEGER))-24000,wait_count=1 WHERE request_id=?").run(r.request_id);
await assert.rejects(()=>v.upload(r.owner,r.grant_id,staged.body,stale));
assert.equal((await v.row(r.request_id,Date.now())).cipher,'');assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));await ch.cancel(proof(r,'cancel'));
// A valid ready-before-deadline capture may be claimed after the grace
// deadline, but strict ready_at equality/late timestamp must fail.
r=await start(true);await capture(r);const ready=db.prepare("SELECT ready_at FROM durable_event_outbox WHERE request_id=?").get(r.request_id).ready_at;
assert(ready>0);db.prepare("UPDATE durable_event_outbox SET wait_started=?,wait_count=1 WHERE request_id=?").run(ready-24000,r.request_id);
assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));
db.prepare("UPDATE durable_event_outbox SET wait_started=? WHERE request_id=?").run(ready-23999,r.request_id);
await new Promise(resolve=>setTimeout(resolve,10));assert(await events.permitsClaim(box,r.request_id));assert.equal((await v.claim(claimProof(r))).request_id,r.request_id);await ch.cancel(proof(r,'cancel'));
// A waiter aborted after upload but before its readiness response must
// scrub capture and refuse the subsequent exact claim.
r=await start(true);const abortAfter=new AbortController(),pendingAbortAfter=v.workerWait(waitProof(r),events,abortAfter.signal,Date.now(),1800);
await new Promise(resolve=>setTimeout(resolve,100));await capture(r);abortAfter.abort();await assert.rejects(()=>pendingAbortAfter);
assert.equal((await v.row(r.request_id,Date.now())).cipher,'');assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));await ch.cancel(proof(r,'cancel'));
// A subscription becomes revoked (or renewing/verifying) before enqueue:
// no stranded active voice request and fresh explicit gesture works.
const srow=db.prepare("SELECT subscription_id FROM durable_event_subscription WHERE box=?").get(box);
for(const state of ['revoked','verifying']){
 db.prepare("UPDATE durable_event_subscription SET state=? WHERE box=?").run(state,box);
 const denied=fresh();denied.proof=sig(keys.keys.reader,intentText(origin,owner,box,denied.ts,denied.nonce));await assert.rejects(()=>v.request(denied,Date.now(),false,true));
 assert.equal(db.prepare("SELECT COUNT(*) AS n FROM durable_voice WHERE box=? AND state IN ('requested','offered','uploading','uploaded','claimed') AND expires>?").get(box,Date.now()).n,0);
}
db.prepare("UPDATE durable_event_subscription SET state='armed' WHERE box=?").run(box);
r=await start(true);await capture(r);assert(await events.permitsClaim(box,r.request_id));
// Simulate revocation after permitsClaim but before actual claim CAS.
db.prepare("UPDATE durable_event_subscription SET state='revoked' WHERE box=?").run(box);
await assert.rejects(()=>v.claim(claimProof(r)));
db.prepare("UPDATE durable_event_subscription SET state='armed',subscription_id='different' WHERE box=?").run(box);
assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));
db.prepare("UPDATE durable_event_subscription SET subscription_id=? WHERE box=?").run(srow.subscription_id,box);await ch.cancel(proof(r,'cancel'));
console.log('PASS atomic DB-time deadline, strict ready-before/claim-after lease, abort after capture scrub, subscription revoke/renew enqueue and claim race');

// The worker may start instantly. Real 10s recording + 5s upload/grant
// delay (simulated network delay only) must survive first 8s wait.
r=await start(true);const slowStart=Date.now(),beforeSlow=deliveries.length;
const slowCapture=(async()=>{await new Promise(resolve=>setTimeout(resolve,15000));return capture(r)})();
assert.deepEqual(await v.workerWait(waitProof(r),events),{state:'waiting'});
assert.deepEqual(await v.workerWait(waitProof(r),events),{state:'ready'});
assert.equal((await slowCapture).wake,'queued');assert.equal(deliveries.length,beforeSlow);
assert(Date.now()-slowStart>=15000&&Date.now()-slowStart<24000);
assert(await events.permitsClaim(box,r.request_id));await v.claim(claimProof(r));await ch.cancel(proof(r,'cancel'));
console.log('PASS real 15s recording+upload delay, readiness after '+(Date.now()-slowStart)+'ms, no duplicate wake');
// Third slice is needed for slow upload. Scaled timing preserves state machine.
r=await start(true);const slower=(async()=>{await new Promise(resolve=>setTimeout(resolve,2100));return capture(r)})();
assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),800),{state:'waiting'});
assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),800),{state:'waiting'});
assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),800),{state:'ready'});
assert.equal((await slower).wake,'queued');await ch.cancel(proof(r,'cancel'));
// New firmware on a compatible gateway with prewake disabled/API mode
// signs intent, but it creates a legacy upload-triggered event.
const fallback=fresh();fallback.proof=sig(keys.keys.reader,intentText(origin,owner,box,fallback.ts,fallback.nonce));
const fb=await v.request(fallback,Date.now(),false,false,true),oldEvents=deliveries.length;
r=await v.row(fb.request_id,Date.now());assert.equal(deliveries.length,oldEvents);await capture(r);
assert.equal(deliveries.length,oldEvents+1);assert.equal((await events.prewakeState(r.request_id)).prewake,0);await ch.cancel(proof(r,'cancel'));

// New signed v2 requests alone have 300s; v1 and legacy routes remain 120s.
async function longStart(early=true,age=0){
 const issued=Date.now()-age,a={...fresh(),ts:issued};a.proof=sig(keys.keys.reader,intentTextV2(origin,owner,box,a.ts,a.nonce));
 const x=await v.request(a,issued,false,early,true,true);assert.equal(x.expires-issued,300000);
 await assert.rejects(()=>v.request(a,issued,false,early,true,true));
 if(early)await events.dispatch(x.request_id);
 return v.row(x.request_id,Date.now());
}
function ageRequest(r,millis){
 db.prepare("UPDATE durable_voice SET issued=issued-?,expires=expires-? WHERE request_id=?").run(millis,millis,r.request_id);
 db.prepare("UPDATE durable_event_outbox SET expires=expires-?,ready_at=CASE WHEN ready_at>0 THEN ready_at-? ELSE 0 END WHERE request_id=?").run(millis,millis,r.request_id);
 return v.row(r.request_id,Date.now());
}
r=await longStart(true,191000);assert.equal(r.expires-r.issued,300000);
await capture(r);db.prepare("UPDATE durable_event_outbox SET ready_at=? WHERE request_id=?").run(r.issued+6000,r.request_id);
assert.equal(r.expires-r.issued,300000);assert(r.expires>Date.now());
assert.deepEqual(await v.workerWait(waitProof(r),events,undefined,Date.now(),20),{state:'ready'});
assert(await events.permitsClaim(box,r.request_id));const late=await v.claim(claimProof(r));assert.equal(late.request_id,r.request_id);
const peer=await crypto.subtle.importKey('raw',Buffer.from(late.meta.epk,'hex'),{name:'ECDH',namedCurve:'P-256'},false,[]);
const shared=await crypto.subtle.deriveBits({name:'ECDH',public:peer},kp.privateKey,256),material=await crypto.subtle.importKey('raw',shared,'HKDF',false,['deriveKey']),ctx=[origin,r.scope,r.owner,r.box,r.grant_id,r.expires].join('\n'),E=new TextEncoder();
const key=await crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:Buffer.from(r.grant_id,'hex'),info:E.encode('dotdock/phone-raw/v1\n'+ctx)},material,{name:'AES-GCM',length:256},false,['decrypt']);
const plain=await crypto.subtle.decrypt({name:'AES-GCM',iv:Buffer.from(late.meta.iv,'hex'),additionalData:E.encode(['dotdock/phone-raw/v1',ctx,late.meta.epk,late.meta.iv,late.meta.length].join('\n'))},key,late.body);
assert.equal(Buffer.from(plain).subarray(0,4).toString(),'RIFF');assert.equal((await v.row(r.request_id,Date.now())).cipher,'');
const pub=await rep.publishPublic(owner,r.request_id,{title:'Weather',nodes:[{type:'hero',icon:'sun',label:'Today',value:'Clear',detail:'Fixture'}]},'A short public answer.',true);
assert(pub.request_id===r.request_id);assert(db.prepare("SELECT expires FROM durable_voice_reply WHERE request_id=?").get(r.request_id).expires<=Date.now()+120000);
await ch.cancel(proof(r,'cancel'));assert(!await events.permitsContext(box,r.request_id));assert.equal(db.prepare("SELECT wire FROM durable_voice_reply WHERE request_id=?").get(r.request_id).wire,'');
// Fresh v2 quickly claimed: message envelope/audio validity remains <=120s.
r=await longStart();await capture(r);await v.workerWait(waitProof(r),events,undefined,Date.now(),20);await v.claim(claimProof(r));
const replyNow=Date.now();
await assert.rejects(()=>rep.publishPublic(owner,r.request_id,{title:'Weather',nodes:[{type:'hero',icon:'sun',label:'Today',value:'Clear',detail:'Fixture'}]},'x'.repeat(161),true));
await rep.publishPublic(owner,r.request_id,{title:'Weather',nodes:[{type:'hero',icon:'sun',label:'Today',value:'Clear',detail:'Fixture'}]},'x'.repeat(160),true,replyNow);
assert.equal(db.prepare("SELECT expires FROM durable_voice_reply WHERE request_id=?").get(r.request_id).expires,replyNow+120000);
await ch.cancel(proof(r,'cancel'));await assert.rejects(()=>rep.publishPublic(owner,r.request_id,{title:'Weather',nodes:[{type:'hero',icon:'sun',label:'Today',value:'Clear',detail:'Fixture'}]},'No late reply.',true));
// Old client times out on same simulated wake; authenticated late worker
// event erases expired capture, no second wake or claim.
r=await start(true);assert.equal(r.expires-r.issued,120000);await capture(r);
db.prepare("UPDATE durable_voice SET issued=issued-191000,expires=expires-191000 WHERE request_id=?").run(r.request_id);
db.prepare("UPDATE durable_event_outbox SET expires=expires-191000,ready_at=ready_at-191000 WHERE request_id=?").run(r.request_id);
await assert.rejects(()=>v.workerWait(waitProof(r),events,undefined,Date.now(),20));
assert.equal(db.prepare("SELECT cipher FROM durable_voice WHERE request_id=?").get(r.request_id).cipher,'');
assert.equal(db.prepare("SELECT state FROM durable_voice WHERE request_id=?").get(r.request_id).state,'revoked');
// Exact expiry equality and post-expiry authenticated cancellation.
r=await longStart();await capture(r);
const equality=Date.now();db.prepare("UPDATE durable_voice SET expires=? WHERE request_id=?").run(equality,r.request_id);r={...r,expires:equality};
assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));assert(await ch.cancel(proof(r,'cancel')));assert.equal(db.prepare("SELECT cipher FROM durable_voice WHERE request_id=?").get(r.request_id).cipher,'');
// v2 on compatible flag-off/API gateway still wakes only at upload.
const beforeV2=deliveries.length;r=await longStart(false);assert.equal(deliveries.length,beforeV2);await capture(r);assert.equal(deliveries.length,beforeV2+1);await ch.cancel(proof(r,'cancel'));
// Revocation/re-pair revision must prevent existing grant/claim even if worker
// wakes late; simulate new revision in DB then restore fixture for cleanup.
r=await longStart(true,191000);await capture(r);
db.prepare("UPDATE durable_link SET revision=revision+1 WHERE box=?").run(box);
assert(!await events.permitsClaim(box,r.request_id));await assert.rejects(()=>v.claim(claimProof(r)));
db.prepare("UPDATE durable_link SET revision=revision-1 WHERE box=?").run(box);await ch.cancel(proof(r,'cancel'));
console.log('PASS v2 300s exact; 191s late wake claim; old 120s denial and wipe; 120s reply cap and 160-byte spoken guard; expiry equality, cancel after claim/reply, old/API fallback, revision change and no duplicate events');

console.log('PASS real local event queue/dispatch mock + early single wake, ready only after encrypted upload, legacy upload-only wake, wrong proof/box/replay, one-use claim, three bounded waits, physical cancellation, no raw data in event.');
