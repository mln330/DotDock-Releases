import assert from 'node:assert/strict';import {spawnSync} from 'node:child_process';import {createHmac} from 'node:crypto';
import {makePairedSubscription,makePairedCallbackJob,signPairedJob,verifyPairedReceipt} from './site/paired-event-dispatch.mjs';
const now=1800000000000,c={scope:'a'.repeat(32),owner:'b'.repeat(64),mode:'synthetic',expires:now+120000},box='c'.repeat(32),key='d'.repeat(64);
const sub=await makePairedSubscription(c,box,{name:'dotdock.request_ready',arguments:{},delivery:{mode:'webhook',url:'https://connectors.api.openai.com/events/fixture',secret:'whsec_'+Buffer.alloc(32,123).toString('base64')}},now);
const v=await makePairedCallbackJob(c,box,sub,'verification',now);
function run(envelope){const p=spawnSync(process.argv[2],[],{input:JSON.stringify(envelope)+'\n',encoding:'utf8'});assert.equal(p.status,0,p.stderr);return p.stdout.trim();}
const signed=await signPairedJob(key,v.payload),receipt=JSON.parse(run(signed));assert.equal((await verifyPairedReceipt(key,v.payload,receipt,now+200,v.challenge)).status,200);
assert.equal(run({...signed,tag:'0'.repeat(64)}),'REJECT');
for(const extra of [{url:'https://connectors.api.openai.com.evil.test/events/x'},{url:'https://connectors.api.openai.com@evil.test/events/x'},{box:'0'.repeat(32)},{owner:'0'.repeat(64)},{scope:'0'.repeat(32)},{expires:now},{expires:now+10001},{headers:{...v.payload.headers,'Content-Length':'1'}},{headers:{...v.payload.headers,'webhook-timestamp':'1799999900'}},{headers:{...v.payload.headers,'webhook-signature':'bad'}},{bodyB64:'@@@@'}])assert.equal(run(await signPairedJob(key,{...v.payload,...extra})),'REJECT',JSON.stringify(extra));
const row={scope:c.scope,owner_scope:c.owner,box,request_id:'f'.repeat(32),event_id:'evt_'+'0'.repeat(32),created_ms:now,expires:now+120000,state:'pending'};
const event=await makePairedCallbackJob(c,box,sub,'event',now,row),e=JSON.parse(run(await signPairedJob(key,event.payload)));assert.equal((await verifyPairedReceipt(key,event.payload,e,now+200)).status,200);
const wrong=JSON.parse(Buffer.from(event.payload.bodyB64,'base64'));wrong.data.box='0'.repeat(32);const b=Buffer.from(JSON.stringify(wrong));assert.equal(run(await signPairedJob(key,{...event.payload,bodyB64:b.toString('base64'),headers:{...event.payload.headers,'Content-Length':String(b.length)}})),'REJECT');
console.log('PASS actual native C++/WebCrypto signed job and receipt wire; 14 malicious input cases rejected. Synthetic local echo only; no TLS or external callback.');
