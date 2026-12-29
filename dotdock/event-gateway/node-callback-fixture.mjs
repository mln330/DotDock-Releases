import assert from 'node:assert/strict';
import {EventEmitter} from 'node:events';
import {createHmac} from 'node:crypto';
import {publicV4,callbackURL,makeTransport,verifyChallenge,deliver,subscriptionId,EVENT} from './node-callback-offline.mjs';
let now=1780000000000,resolveHits=0,dialHits=0,mode='ok',dns=[{address:'8.8.8.8',family:4}],seen=[];
const host='callback.example.invalid',allowedHosts=new Set([host]),scope='a'.repeat(32),id=subscriptionId('fake-owner',scope,'https://'+host+'/synthetic');
const secret='whsec_'+Buffer.alloc(32,7).toString('base64');
const sub={id,url:'https://'+host+'/synthetic',secret,expires:now+60000};
const fakeResolve=async h=>{assert.equal(h,host);resolveHits++;return dns};
function fakeRequest(opts,handler){
 dialHits++;assert.equal(opts.hostname,host);assert.equal(opts.servername,host);assert.equal(opts.rejectUnauthorized,true);assert.equal(opts.agent,false);assert.equal(opts.port,443);
 opts.lookup(host,{all:false},(err,ip,v)=>{assert.ifError(err);assert.equal(ip,'8.8.8.8');assert.equal(v,4)});
 const req=new EventEmitter();req.destroy=()=>{};
 req.end=body=>{seen.push({opts,body});const h=opts.headers,obj=JSON.parse(body);assert.equal(h['webhook-signature'],'v1,'+createHmac('sha256',Buffer.alloc(32,7)).update(h['webhook-id']+'.'+h['webhook-timestamp']+'.').update(body).digest('base64'));
 queueMicrotask(()=>{let r=new EventEmitter();r.statusCode=mode==='redirect'?302:200;r.headers={'content-type':'application/json'};r.destroy=()=>{};handler(r);r.emit('data',Buffer.from(mode==='oversize'?'x'.repeat(2049):JSON.stringify(obj.type==='verification'?{challenge:mode==='mismatch'?'wrong':obj.challenge}:{ok:true})));r.emit('end')})};return req;
}
const send=makeTransport({allowedHosts,resolve:fakeResolve,request:fakeRequest,clock:()=>now});
const active=async()=>true,job={requestId:'b'.repeat(32),eventId:'evt_'+'c'.repeat(32),created:now,expires:now+50000,attempts:0};
for(const ip of ['127.0.0.1','10.0.0.1','169.254.169.254','100.64.0.1','192.0.2.1','198.18.0.1','224.0.0.1','240.0.0.1','::1','::ffff:8.8.8.8','2001:db8::1'])assert.equal(publicV4(ip),false);
assert.equal(publicV4('8.8.8.8'),true);
for(const url of ['http://'+host,'https://foo@'+host,'https://'+host+':444','https://'+host+'/#x','https://127.0.0.1','https://unapproved.invalid'])assert.throws(()=>callbackURL(url,allowedHosts));
assert.equal(await verifyChallenge(sub,send,active,now+10000,()=>now),true);
assert.equal(await deliver(sub,job,send,active,()=>now).then(r=>r.status),200);
assert.deepEqual(JSON.parse(seen.at(-1).body),{eventId:job.eventId,name:EVENT,timestamp:new Date(job.created).toISOString(),data:{request_id:job.requestId},cursor:null});
await deliver(sub,{...job,attempts:1},send,active,()=>now);
assert.equal(seen.at(-1).opts.headers['webhook-id'],job.eventId);
for(const m of ['redirect','oversize']){mode=m;await assert.rejects(deliver(sub,job,send,active,()=>now))}
mode='mismatch';await assert.rejects(verifyChallenge(sub,send,active,now+10000,()=>now));mode='ok';
for(const answers of [[{address:'127.0.0.1',family:4}],[{address:'8.8.8.8',family:4},{address:'10.1.1.1',family:4}],[{address:'2001:db8::1',family:6}],[]]){dns=answers;let d=dialHits;await assert.rejects(deliver(sub,job,send,active,()=>now));assert.equal(dialHits,d)}
dns=[{address:'8.8.8.8',family:4}];let d=dialHits;
await assert.rejects(deliver(sub,job,send,async()=>false,()=>now));assert.equal(dialHits,d);
let checks=0;await assert.rejects(deliver(sub,job,send,async()=>++checks===1,()=>now));assert.equal(dialHits,d);
await assert.rejects(deliver(sub,{...job,attempts:3},send,active,()=>now));assert.equal(dialHits,d);
await assert.rejects(deliver(sub,{...job,expires:now},send,active,()=>now));assert.equal(dialHits,d);
console.log('PASS mock DNS and HTTPS only: public pinned IPv4, hostname TLS, exact HMAC/challenge, redirects/private/mixed addresses blocked, opaque repeated ID, limits/revoke checks; no real resolution/network.');
