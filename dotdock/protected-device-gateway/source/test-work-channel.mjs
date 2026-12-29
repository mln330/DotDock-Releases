import assert from 'node:assert/strict';
import {DatabaseSync} from 'node:sqlite';
import {randomBytes,createHmac,createDecipheriv} from 'node:crypto';
import {readFileSync,readdirSync} from 'node:fs';
import {DurableD1} from './durable-d1.mjs';
import {deviceOffer,derive} from './deps/pairing-ecdh.mjs';
import {deviceConfirmationProof} from './deps/site/pairing-crypto.mjs';
import {WorkChannel,validWorkOnlyStatus} from './work-channel.mjs';
import {createProtectedWorkHandler} from './work-handler.mjs';
const db=new DatabaseSync(':memory:');
for(const f of readdirSync('drizzle').sort())db.exec(readFileSync('drizzle/'+f,'utf8'));
function run(x){const s=db.prepare(x.sql),before=Number(db.prepare('SELECT total_changes() AS n').get().n);if(/^\s*SELECT/i.test(x.sql)||/\bRETURNING\b/i.test(x.sql)){const results=s.all(...x.args);return {results,meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}s.run(...x.args);return {meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}
const D1={prepare(sql){return{bind(...args){return{sql,args,first:async()=>db.prepare(sql).get(...args),run:async()=>run({sql,args})}}}},batch:async stmts=>{db.exec('BEGIN IMMEDIATE');try{const r=stmts.map(run);db.exec('COMMIT');return r}catch(e){db.exec('ROLLBACK');throw e}}};
const wrap=randomBytes(32).toString('hex'),owner=randomBytes(32).toString('hex'),other=randomBytes(32).toString('hex'),link=new DurableD1(D1,wrap);
const principal={verified:true,owner},foreign={verified:true,owner:other};
async function pair(owner){
 const d=deviceOffer(),box=d.qr.pairId,now=Date.now(),p=await link.begin(d.qr,owner,now),keys=derive(d.privateKey,'device',d.qr,p.response);
 await link.ownerAccept(box,owner,p.code,now+1);await link.deviceAccept(box,await deviceConfirmationProof(keys.keys.reader.toString('hex'),box,keys.transcriptHash,keys.sas),now+2);return {box,keys:keys.keys};
}
const a=await pair(owner),b=await pair(other),c=await pair(owner);let consent=false,secure=false,publish=false;
let approved=['DotDock','ExampleProject'];const rd=randomBytes(32).toString('hex'),receipt=q=>({...q,verified:true,digest:rd,projects:approved});
const channel=new WorkChannel({db:D1,wrap,authorizeConsent:async q=>consent?receipt(q):null,
 verifyProtectedHardware:async q=>secure?{...receipt(q),protectedStorage:true,privateDisplay:true}:null,authorizePublisher:async()=>publish});
const status={version:1,work:[{title:'DotDock fixture',detail:'Synthetic only',blocked:false},{title:'ExampleProject fixture',detail:'Synthetic only',blocked:false}],completed:[{title:'DotDock example',detail:'Synthetic only'}],reports:[{title:'Project status',summary:'Synthetic only',detail:'Synthetic fixture'}],reminders:null,actions:null,usage:null};
const read=(d,ts=Date.now(),nonce=randomBytes(16).toString('hex'))=>({box:d.box,ts,nonce,proof:createHmac('sha256',d.keys.reader).update('read\n'+d.box+'\n'+ts+'\n'+nonce).digest('hex')});
await assert.rejects(()=>channel.grant(principal,a.box));consent=true;await assert.rejects(()=>channel.grant(principal,a.box));secure=true;
await assert.rejects(()=>channel.grant({verified:false,owner},a.box));await assert.rejects(()=>channel.grant(foreign,a.box));
assert.equal((await channel.grant(principal,a.box)).scope,'dotdock-project-work-only-v1');
await assert.rejects(()=>channel.grant(principal,a.box));assert.equal(await channel.read(read(a)),null);
// A different host policy under the same old receipt cannot expand authority.
approved=['DotDock','NewProject'];await assert.rejects(()=>channel.read(read(a)));approved=['ExampleProject','DotDock'];assert.equal(await channel.read(read(a)),null);approved=['DotDock','ExampleProject'];
await assert.rejects(()=>channel.publish(principal,a.box,status));publish=true;
assert(!validWorkOnlyStatus(status));assert(!validWorkOnlyStatus(status,[]));assert(!validWorkOnlyStatus(status,['DotDock','DotDock']));assert(validWorkOnlyStatus(status,['DotDock','ExampleProject']));for(const x of [{...status,reminders:[]},{...status,actions:[]},{...status,usage:{label:'fake',percent:10,reset_seconds:10}},{...status,work:[...status.work,...status.work]},{...status,work:[{title:'Other project',detail:'Synthetic',blocked:false}]},{...status,completed:[...status.completed,...status.completed]},{...status,reports:[{title:'Other report',summary:'Synthetic',detail:'Synthetic'}]}]){assert(!validWorkOnlyStatus(x,['DotDock','ExampleProject']));await assert.rejects(()=>channel.publish(principal,a.box,x))}
await assert.rejects(()=>channel.publish(foreign,a.box,status));await assert.rejects(()=>channel.publish(principal,c.box,status));await assert.rejects(()=>channel.read(read(b)));await assert.rejects(()=>channel.read(read(c)));
const now=Date.now(),r=await channel.publish(principal,a.box,status,now);assert.equal(r.expires,now+7200000);
const q=read(a),wire=await channel.read(q),f=JSON.parse(wire);
assert.equal(f[1],a.box);assert.equal(f[2],r.seq);assert.equal(f[4],r.expires);
const decrypt=createDecipheriv('aes-256-gcm',a.keys.status,Buffer.from(f[5],'hex'));decrypt.setAAD(Buffer.from(JSON.stringify(f.slice(0,5))));decrypt.setAuthTag(Buffer.from(f[7],'hex'));assert.deepEqual(JSON.parse(Buffer.concat([decrypt.update(Buffer.from(f[6],'hex')),decrypt.final()]).toString()),status);
const stored=db.prepare('SELECT wire FROM protected_work_view WHERE box=?').get(a.box).wire;assert.equal(stored,wire);assert(!stored.includes('Synthetic'));assert.equal(db.prepare('SELECT COUNT(*) AS n FROM durable_view').get().n,0);
// Device persists the last accepted sequence but loses the UI on a cold
// boot. A fresh authenticated restore must give a higher sequence and the
// same deadline; no plaintext status is ever persisted by the gateway.
const restoreRead=(d,floor,ts=Date.now(),nonce=randomBytes(16).toString('hex'))=>({box:d.box,ts,nonce,restore_after:floor,proof:createHmac('sha256',d.keys.reader).update('read-restore\n'+d.box+'\n'+ts+'\n'+nonce+'\n'+floor).digest('hex')});
assert.equal(await channel.read(restoreRead(a,0)),wire);
const cold=restoreRead(a,r.seq),refreshed=JSON.parse(await channel.read(cold));
assert.equal(refreshed[2],r.seq+1);assert.equal(refreshed[3],f[3]);assert.equal(refreshed[4],r.expires);
const restoredDec=createDecipheriv('aes-256-gcm',a.keys.status,Buffer.from(refreshed[5],'hex'));restoredDec.setAAD(Buffer.from(JSON.stringify(refreshed.slice(0,5))));restoredDec.setAuthTag(Buffer.from(refreshed[7],'hex'));assert.deepEqual(JSON.parse(Buffer.concat([restoredDec.update(Buffer.from(refreshed[6],'hex')),restoredDec.final()]).toString()),status);
await assert.rejects(()=>channel.read(cold));await assert.rejects(()=>channel.read({...restoreRead(a,refreshed[2]),restore_after:0}));
assert.equal(JSON.parse(await channel.read(read(a)))[2],refreshed[2]);
// Simulate a newer voice sequence, followed by another cold boot.
db.prepare('UPDATE durable_link SET seq=? WHERE box=?').run(refreshed[2]+1,a.box);
const afterVoice=JSON.parse(await channel.read(restoreRead(a,refreshed[2]+1)));
assert.equal(afterVoice[2],refreshed[2]+2);assert.equal(afterVoice[4],r.expires);
await assert.rejects(()=>channel.read(q));await assert.rejects(()=>channel.read({...read(a),proof:'0'.repeat(64)}));await assert.rejects(()=>channel.read(read(a,now-31000)));assert.equal(await channel.read(read(a,r.expires),r.expires),null);
// Real isolated Request entrypoint, fail-closed default, no trusted client headers.
const origin='https://fixture-protected.chatgpt.site',who=new WeakMap(),opts={origin,channel,resolvePlatformPrincipal:async req=>who.get(req)};
const h=createProtectedWorkHandler({...opts,enabled:true}),off=createProtectedWorkHandler(opts);
const request=(path,body,to=origin)=>{const b=JSON.stringify(body);return new Request(to+path,{method:'POST',body:b,headers:{'content-type':'application/json','content-length':String(Buffer.byteLength(b)),'x-fake-owner':owner}})};
assert.equal((await off.device(request('/durable/device/read',read(a)))).status,403);
assert.equal((await h.device(request('/durable/device/read',read(a),'https://other.chatgpt.site'))).status,403);
assert.equal((await h.device(request('/durable/device/read',{...read(a),extra:'x'.repeat(520)}))).status,403);
assert.equal((await h.device(request('/durable/device/read',read(a)))).status,200);secure=false;assert.equal((await h.device(request('/durable/device/read',read(a)))).status,403);secure=true;consent=false;assert.equal((await h.device(request('/durable/device/read',read(a)))).status,403);consent=true;
const mcp={jsonrpc:'2.0',id:1,method:'tools/call',params:{name:'publish_protected_device_work_status',arguments:{box:a.box,status}}};
let req=request('/mcp',{});assert((await h.mcp(req,mcp)).error);
req=request('/mcp',{});who.set(req,foreign);assert((await h.mcp(req,mcp)).error);
req=request('/mcp',{});who.set(req,principal);assert((await h.mcp(req,mcp)).result.content);
await assert.rejects(()=>channel.revoke(foreign,a.box));assert.deepEqual(await channel.revoke(principal,a.box),{revoked:true});
await assert.rejects(()=>channel.publish(principal,a.box,status));await assert.rejects(()=>channel.read(read(a)));await assert.rejects(()=>channel.grant(principal,a.box));assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_work_view').get().n,0);
await channel.grant(principal,c.box);await channel.publish(principal,c.box,status);
await link.revoke(owner,c.box);await assert.rejects(()=>channel.read(read(c)));await assert.rejects(()=>channel.publish(principal,c.box,status));assert.equal(await channel.prune(),0);assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_work_view').get().n,0);
console.log('PASS actual D1-compatible protected status channel: independent consent and hardware grant, exact owner/device, scope, encrypted wire, ciphertext-only status store, replay, expiry, revocation and wrong owner/device denial.');
