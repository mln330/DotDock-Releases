import assert from 'node:assert/strict';
import {DatabaseSync} from 'node:sqlite';
import {randomBytes,createHmac,createDecipheriv} from 'node:crypto';
import {readFileSync,readdirSync} from 'node:fs';
import {DurableD1} from './durable-d1.mjs';
import {deviceOffer,derive} from './deps/pairing-ecdh.mjs';
import {deviceConfirmationProof} from './deps/site/pairing-crypto.mjs';
import {WorkChannel,validWorkOnlyStatus} from './work-channel.mjs';
import {DashboardChannel,DashboardScope,validDashboardStatus} from './dashboard-channel.mjs';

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
const a=await pair(owner),b=await pair(other),c=await pair(owner);
let workConsent=true,dashboardConsent=false,secure=true,publish=true;
const wd=randomBytes(32).toString('hex'),dd=randomBytes(32).toString('hex'),hd=randomBytes(32).toString('hex');
const receipt=(q,digest)=>({...q,verified:true,digest,projects:['DotDock','ExampleProject']});
const hardware=async q=>secure?{...receipt(q,hd),protectedStorage:true,privateDisplay:true}:null;
const work=new WorkChannel({db:D1,wrap,authorizeConsent:async q=>workConsent?receipt(q,wd):null,verifyProtectedHardware:hardware,authorizePublisher:async()=>publish});
const extra=new DashboardChannel({db:D1,wrap,authorizeConsent:async q=>dashboardConsent?receipt(q,dd):null,verifyProtectedHardware:hardware,authorizePublisher:async()=>publish,work});
const status={version:1,work:[{title:'DotDock fixture',detail:'Synthetic only',blocked:false}],completed:[{title:'ExampleProject fixture',detail:'Synthetic only'}],reports:[{title:'Project status',summary:'Synthetic only',detail:'Synthetic'}],reminders:[{title:'Synthetic reminder',when:'2026-12-30 08:00 PT',urgency:1}],actions:[{title:'Synthetic action task',detail:'Due 2026-12-31',due:false}],usage:{label:'Work/Codex weekly',percent:42,reset_seconds:604800}};
const workStatus={...status,reminders:null,actions:null,usage:null};
const read=(d,mode='read-dashboard',floor=undefined,ts=Date.now(),nonce=randomBytes(16).toString('hex'))=>({box:d.box,ts,nonce,proof:createHmac('sha256',d.keys.reader).update(mode+'\n'+d.box+'\n'+ts+'\n'+nonce+(floor===undefined?'':'\n'+floor)).digest('hex'),...(floor===undefined?{}:{restore_after:floor})});
function decode(d,wire){const f=JSON.parse(wire),dec=createDecipheriv('aes-256-gcm',d.keys.status,Buffer.from(f[5],'hex'));dec.setAAD(Buffer.from(JSON.stringify(f.slice(0,5))));dec.setAuthTag(Buffer.from(f[7],'hex'));return JSON.parse(Buffer.concat([dec.update(Buffer.from(f[6],'hex')),dec.final()]).toString())}
assert(validDashboardStatus(status,['DotDock','ExampleProject']));assert(validDashboardStatus(workStatus,['DotDock','ExampleProject']));assert(!validWorkOnlyStatus(status,['DotDock','ExampleProject']));
for(const x of [{...status,reminders:[{...status.reminders[0],notes:'synthetic extra field'}]},{...status,reminders:[{...status.reminders[0],when:'Call family'}]},{...status,actions:[{...status.actions[0],detail:'Unstructured synthetic notes'}]},{...status,actions:[{...status.actions[0],detail:'Due 2026-99-31'}]},{...status,usage:{...status.usage,label:'Dot quota'}},{...status,usage:{...status.usage,reset_seconds:604801}},{...status,usage:{...status.usage,percent:101}},{...status,work:[{...status.work[0],title:'Other private account'}]},{...status,notes:'Extra field'}])assert(!validDashboardStatus(x,['DotDock','ExampleProject']));
await work.grant(principal,a.box);
await assert.rejects(()=>extra.grant(principal,a.box));dashboardConsent=true;
await assert.rejects(()=>extra.grant(principal,c.box));await assert.rejects(()=>extra.grant(foreign,a.box));
secure=false;await assert.rejects(()=>extra.grant(principal,a.box));secure=true;
assert.equal((await extra.grant(principal,a.box)).scope,DashboardScope);
await assert.rejects(()=>extra.read(read(b)));await assert.rejects(()=>extra.publish(foreign,a.box,status));
const n=Date.now(),published=await extra.publish(principal,a.box,status,n);
const normal=read(a),wire=await extra.read(normal),decoded=decode(a,wire);
assert.deepEqual(decoded,status);
assert(!db.prepare('SELECT wire FROM protected_dashboard_view WHERE box=?').get(a.box).wire.includes('Synthetic'));
await assert.rejects(()=>extra.read(normal));
await assert.rejects(()=>work.read(read(a)));
await assert.rejects(()=>extra.read(read(a,'read')));
await assert.rejects(()=>work.publish(principal,a.box,status));
const old=await work.publish(principal,a.box,workStatus);
assert.deepEqual(decode(a,await work.read(read(a,'read'))),workStatus);
assert.deepEqual(decode(a,await extra.read(read(a))),status);
// Real stored dashboard survives newer work/voice seq and cold restart,
// but only with a fresh scoped proof, preserving original TTL.
const restored=await extra.read(read(a,'read-dashboard-restore',old.seq));
assert.equal(JSON.parse(restored)[2],old.seq+1);assert.equal(JSON.parse(restored)[4],published.expires);
assert.deepEqual(decode(a,restored),status);
assert.equal(await extra.read(read(a,'read-dashboard-restore',old.seq+1,published.expires),published.expires),null);
dashboardConsent=false;await assert.rejects(()=>extra.read(read(a)));await assert.rejects(()=>extra.publish(principal,a.box,status));
assert.deepEqual(decode(a,await work.read(read(a,'read'))),workStatus);
assert.deepEqual(await extra.revoke(principal,a.box),{revoked:true});
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_dashboard_view').get().n,0);
assert.equal(db.prepare('SELECT state FROM protected_work_grant WHERE box=?').get(a.box).state,'active');
dashboardConsent=true;await work.grant(principal,c.box);await extra.grant(principal,c.box);await extra.publish(principal,c.box,status);
await work.revoke(principal,c.box);
assert.equal(db.prepare('SELECT state FROM protected_dashboard_grant WHERE box=?').get(c.box).state,'revoked');
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_dashboard_view').get().n,0);
await assert.rejects(()=>extra.read(read(c)));
await work.grant(foreign,b.box);await extra.grant(foreign,b.box);await extra.publish(foreign,b.box,status);
await link.revoke(other,b.box);
assert.equal(db.prepare('SELECT state FROM protected_dashboard_grant WHERE box=?').get(b.box).state,'revoked');
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_dashboard_view').get().n,0);
await assert.rejects(()=>extra.read(read(b)));
console.log('PASS independent dashboard grant, work-only default/reject, encrypted scoped read, wrong owner/hardware/consent/replay rejects, exact bounded metadata, restore after newer work seq preserves expiry, dashboard/work/account revoke cleanup; synthetic fixtures only.');
