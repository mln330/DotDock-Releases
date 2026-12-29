import assert from 'node:assert/strict';
import {EventEmitter} from 'node:events';
import {sealJob,verifyReceipt,makeTrustedSender,completePublicV4,pinnedSignedPost,publicV6} from './trusted-commissioning-sender.mjs';
const key=Buffer.alloc(32,7),owner='b'.repeat(64),scope='a'.repeat(32),host='callback.example.com', now=()=>1798060000000;
const err=code=>Object.assign(Error(code),{code});
const absent=async()=>{throw err('ENODATA')};
assert.deepEqual(await completePublicV4(host,{a:async()=>['1.1.1.1'],aaaa:absent}),['1.1.1.1']);
for(const answers of [['127.0.0.1'],['1.1.1.1','10.0.0.1'],[]])await assert.rejects(completePublicV4(host,{a:async()=>answers,aaaa:absent}));
for(const f of [async()=>['2606:4700:4700::1111','fc00::1'],async()=>['::1'],async()=>{throw err('ENOTFOUND')},async()=>{throw err('SERVFAIL')},()=>new Promise(()=>{})])await assert.rejects(completePublicV4(host,{a:async()=>['1.1.1.1'],aaaa:f,timeoutMs:5}));
const observedA=['172.64.149.72','104.18.38.184'],observedAAAA=['2a06:98c1:310b::ac40:9548','2a06:98c1:3103::6812:26b8'];
assert.deepEqual(await completePublicV4('connectors.api.openai.com',{a:async()=>observedA,aaaa:async()=>observedAAAA}),observedA);
for(const ip of [...observedAAAA,'2606:4700:4700::1111','2001:4860:4860::8888','2A06:98C1:310B:0:0:0:AC40:9548'])assert.equal(publicV6(ip),true,ip);
for(const ip of ['::','::1','::ffff:127.0.0.1','::ffff:7f00:1','::192.168.0.1','fc00::1','fd00::1','fe80::1','ff02::1','64:ff9b::1','100::1','2001::1','2001:1ff::1','2001:db8::1','2002::1','3ffe::1','3fff::1','3fff:fff::1','4000::1','2a06::1%eth0','2a06:::1','2a06:zz::1','2a06:1:2:3:4:5:6:7:8','not-an-ip',''])assert.equal(publicV6(ip),false,ip);
await assert.rejects(completePublicV4(host,{a:async()=>[],aaaa:async()=>observedAAAA}),/nonpublic/);
await assert.rejects(completePublicV4(host,{a:async()=>observedA,aaaa:async()=>[...observedAAAA,'fd00::1']}),/nonpublic/);
let connections=0,written=0,peer='1.1.1.1',authorized=true;
function fake(opts,cb){
 connections++;assert.equal(opts.rejectUnauthorized,true);assert.equal(opts.servername,host);assert.equal(opts.agent,false);
 opts.lookup(host,{all:false},(e,ip)=>{assert.ifError(e);assert.equal(ip,'1.1.1.1')});
 const req=new EventEmitter();req.destroy=()=>{};
 req.end=b=>{written++;const res=new EventEmitter();res.statusCode=200;res.headers={'content-type':'application/json'};res.destroy=()=>{};cb(res);res.emit('data',Buffer.from(JSON.stringify({challenge:JSON.parse(b).challenge})));res.emit('end')};
 queueMicrotask(()=>{const s=new EventEmitter();s.remoteAddress=peer;s.authorized=authorized;req.emit('socket',s);s.emit('secureConnect')});
 return req;
}
const b=Buffer.from(JSON.stringify({type:'verification',challenge:'d'.repeat(48)}));
const job={version:1,owner,scope,id:'1'.repeat(32),nonce:'2'.repeat(32),expires:now()+9000,url:'https://'+host+'/callback',headers:{'Content-Type':'application/json','Content-Length':String(b.length),'webhook-id':'msg_verification_'+'3'.repeat(32),'webhook-timestamp':String(now()/1000),'webhook-signature':'v1,'+Buffer.alloc(32,4).toString('base64'),'X-MCP-Subscription-Id':'sub_'+'4'.repeat(64)},bodyB64:b.toString('base64')};
const sender=makeTrustedSender({key,owner,scope,allowedHosts:new Set([host]),resolve:async()=>['1.1.1.1'],post:(u,b,h,pin,ms,opts)=>pinnedSignedPost(u,b,h,pin,ms,{...opts,request:fake}),now});
const sealed=sealJob(key,job);const receipt=await sender(sealed);assert.equal(connections,1);assert.equal(written,1);
assert.equal(JSON.parse(verifyReceipt(key,receipt,job,now()).body).challenge,'d'.repeat(48));
assert.equal(verifyReceipt(key,{...receipt,status:201},job,now()),null);assert.equal(verifyReceipt(key,receipt,{...job,nonce:'f'.repeat(32)},now()),null);assert.equal(verifyReceipt(key,receipt,job,job.expires),null);
await assert.rejects(sender(sealed),/replay/);
await assert.rejects(sender({...sealed,url:'https://evil.example.com/'}),/auth/);
await assert.rejects(sender(sealJob(key,{...job,nonce:'5'.repeat(32),url:'https://evil.example.com/'})));
await assert.rejects(sender(sealJob(key,{...job,nonce:'6'.repeat(32),owner:'f'.repeat(64)})),/binding/);
assert.equal(connections,1);
peer='10.0.0.1';await assert.rejects(sender(sealJob(key,{...job,nonce:'7'.repeat(32)})),/peer_mismatch/);assert.equal(written,1);
peer='1.1.1.1';authorized=false;await assert.rejects(sender(sealJob(key,{...job,nonce:'8'.repeat(32)})),/peer_mismatch/);assert.equal(written,1);
console.log('PASS explicit DNS A+AAAA negative/failure/dual-stack public/mixed-private; trusted lease HMAC and replay/owner/expiry; authenticated pinned peer before write; receipt tampering blocked. Synthetic network ONLY.');
const {makeRegistryRelay}=await import('./trusted-commissioning-sender.mjs');
const {verifyChallenge}=await import('./node-callback-offline.mjs');
const {randomBytes}=await import('node:crypto');
authorized=true;
const relay=makeRegistryRelay({key,owner,scope,allowedHosts:new Set([host]),dispatch:sender,randomId:()=>randomBytes(16).toString('hex'),now});
assert.equal(await verifyChallenge({id:'sub_'+'4'.repeat(64),url:job.url,secret:'whsec_'+Buffer.alloc(32,9).toString('base64')},relay,async()=>true,now()+9000,now),true);
const forged=makeRegistryRelay({key,owner,scope,allowedHosts:new Set([host]),dispatch:async j=>({status:200,bodyB64:j.bodyB64}),randomId:()=>randomBytes(16).toString('hex'),now});
await assert.rejects(verifyChallenge({id:'sub_'+'4'.repeat(64),url:job.url,secret:'whsec_'+Buffer.alloc(32,9).toString('base64')},forged,async()=>true,now()+9000,now),/unverified/);
console.log('PASS registry verifyChallenge through restricted relay, unsigned simulated echo rejected.');

const normalized=sealJob(key,{...job,nonce:'9'.repeat(32)});
const received=Object.fromEntries(Object.entries(normalized).reverse());
received.headers=Object.fromEntries(Object.entries(normalized.headers).reverse().map(([k,v])=>[k.toLowerCase(),v]));
assert.ok(verifyReceipt(key,await sender(received),received,now()));
const duplicate={...received,headers:{...received.headers,'Content-Type':'application/json'}};
await assert.rejects(sender(duplicate),/headers/);
const tampered={...received,headers:{...received.headers,'webhook-signature':'v1,'+Buffer.alloc(32,8).toString('base64')}};
await assert.rejects(sender(tampered),/auth/);
const changedCase={...received,headers:{...received.headers,'webhook-signature':'V1,'+Buffer.alloc(32,4).toString('base64')}};
await assert.rejects(sender(changedCase),/auth/);
console.log('PASS exact canonical platform job under reordered JSON/lowercase headers; base64 signature retained, duplicate/case-collision and modified values rejected.');

// Server claim-based remaining time is independent of local wall clock.
// Test exact ±1s/±5s skew plus elapsed monotonic time; no deadline widening.
for(const delta of [-5000,-1000,1000,5000]){
 let mono=1000,posted=false;
 const skewSender=makeTrustedSender({key,owner,scope,allowedHosts:new Set([host]),now:()=>now()+delta,mono:()=>mono,resolve:async()=>{mono+=250;return ['1.1.1.1']},post:async(u,body,h,pin,budget)=>{assert.ok(budget<=2250);posted=true;return {status:200,contentType:'application/json',bodyB64:Buffer.from(JSON.stringify({challenge:JSON.parse(body).challenge})).toString('base64')}}});
 await skewSender(sealJob(key,job),{serverAt:now()+6500,deadlineMono:3500});assert.equal(posted,true);
 await assert.rejects(skewSender(sealJob(key,{...job,nonce:'f'.repeat(32)}),{serverAt:now()+6500,deadlineMono:mono-1}),/binding/);
}
console.log('PASS claim-relative monotonic remaining time at exact ±1s / ±5s helper wall-clock offset; expired leases fail closed.');
