// Local SQLite fault-sequence proof for a future Sites/D1 outbox.
// Uses the actual v25 request Worker and migration. Test schema is NOT a deployed migration.
// No real event subscription, external host, model call or credentials.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import os from 'node:os';
import path from 'node:path';
import {DatabaseSync} from 'node:sqlite';
import {makeWorker,ownerHash} from '../../browser/unified-lab/generic-worker.mjs';
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'dotdock-wake-fault-'));
const file=path.join(dir,'fixture.db');
let db=new DatabaseSync(file);
let now=1780000000000,networkCalls=0;
globalThis.fetch=async()=>{networkCalls++;throw Error('Unexpected network')};
const scope='a'.repeat(32),owner='fixture-owner',hash=await ownerHash(scope,owner),origin='https://fixture.invalid',w=makeWorker(()=>now);
const DB={prepare(s){return{bind(...p){return{first:async()=>db.prepare(s).get(...p)||null,run:async()=>({meta:{changes:Number(db.prepare(s).run(...p).changes)}}),execute:()=>s.trim().startsWith('SELECT')?{results:db.prepare(s).all(...p),meta:{changes:0}}:{results:[],meta:{changes:Number(db.prepare(s).run(...p).changes)}}}}}},batch:async a=>{db.exec('BEGIN');try{const out=a.map(x=>x.execute());db.exec('COMMIT');return out}catch(e){db.exec('ROLLBACK');throw e}}};
const env={DB,GENERIC_MODE:'commission',GENERIC_SCOPE:scope,GENERIC_OWNER_HASH:hash,GENERIC_ORIGIN:origin,PRIVATE_OWNER_GATE_ATTESTED:'true',GENERIC_SUPERVISED_ATTESTED:'true',GENERIC_START_MS:String(now),GENERIC_EXPIRES_MS:String(now+120000)};
const headers={'Origin':origin,'Sec-Fetch-Site':'same-origin','X-DotDock-Request':'generic-v1','Content-Type':'application/json','oai-authenticated-user-id':owner};
const post=(route,body,ownerGate=true)=>w.fetch(new Request(origin+route,{method:'POST',headers:ownerGate?headers:{'Content-Type':'application/json','oai-authenticated-user-id':owner},body:JSON.stringify(body)}),env);
const query=(s,...p)=>db.prepare(s).get(...p),run=(s,...p)=>db.prepare(s).run(...p);
const reopen=()=>{db.close();db=new DatabaseSync(file)};
const claim=async id=>(await (await post('/mcp',{jsonrpc:'2.0',id:1,method:'tools/call',params:{name:'claim_pending_generic',arguments:{request_id:id}}},false)).json()).result.structuredContent.requests;
const cancel=async id=>{const n=await(await post('/api/request-nonce',{purpose:'cancel',request_id:id})).json();assert.equal((await post('/api/request-cancel',{request_id:id,nonce:n.nonce})).status,200)};
async function submit(id){
 const n=await(await post('/api/request-nonce',{})).json();
 const body={nonce:n.nonce,submission_id:id.repeat(32),transcript:'Fictional chart',source:'native_voice',consent:true};
 const res=await post('/api/requests',body);assert.equal(res.status,202);return {id:(await res.json()).request_id,body};
}
try{
db.exec(fs.readFileSync(new URL('../../browser/drizzle/0003_generic_requests.sql',import.meta.url),'utf8'));
db.exec(`
CREATE TABLE wake_binding(scope TEXT PRIMARY KEY,owner_hash TEXT NOT NULL,generation TEXT NOT NULL,active INTEGER NOT NULL,expires_ms INTEGER NOT NULL);
CREATE TABLE wake_outbox(scope TEXT NOT NULL,owner_hash TEXT NOT NULL,request_id TEXT NOT NULL,generation TEXT NOT NULL,event_id TEXT NOT NULL UNIQUE,
 created_ms INTEGER NOT NULL,expires_ms INTEGER NOT NULL,state TEXT NOT NULL CHECK(state IN('pending','leased','delivered','dead')),
 lease_id TEXT,lease_until INTEGER,attempts INTEGER NOT NULL DEFAULT 0,PRIMARY KEY(scope,request_id));
-- A trigger fires only for a genuinely inserted request. A rejected/ignored INSERT cannot create an outbox entry.
-- This is a local candidate; actual D1 migration support and registry integration remain to be validated.
CREATE TRIGGER fixture_wake_after_insert AFTER INSERT ON generic_requests WHEN NEW.state='pending' BEGIN
 INSERT INTO wake_outbox(scope,owner_hash,request_id,generation,event_id,created_ms,expires_ms,state)
 SELECT NEW.scope,NEW.owner_hash,NEW.request_id,w.generation,'evt_' || NEW.scope || '_' || NEW.request_id,
 NEW.created_ms,MIN(NEW.expires_ms,w.expires_ms,s.expires_ms),'pending'
 FROM wake_binding w JOIN generic_sessions s ON s.scope=w.scope AND s.owner_hash=w.owner_hash
 WHERE w.scope=NEW.scope AND w.owner_hash=NEW.owner_hash AND w.active=1 AND s.revoked=0
 AND w.expires_ms>NEW.created_ms AND s.expires_ms>NEW.created_ms;
END;
`);
run("INSERT INTO wake_binding VALUES(?,?,?,1,?)",scope,hash,'fixture-generation',now+120000);
const out=id=>query('SELECT * FROM wake_outbox WHERE scope=? AND owner_hash=? AND request_id=?',scope,hash,id);
const count=()=>query('SELECT COUNT(*) AS n FROM wake_outbox').n;
const lease=(id,token)=>query(`UPDATE wake_outbox AS o SET state='leased',lease_id=?,lease_until=MIN(expires_ms,?),attempts=attempts+1
 WHERE scope=? AND owner_hash=? AND request_id=? AND expires_ms>? AND attempts<3 AND (state='pending' OR state='leased' AND lease_until<=?)
 AND EXISTS(SELECT 1 FROM generic_requests r JOIN generic_sessions s ON s.scope=r.scope AND s.owner_hash=r.owner_hash
 JOIN wake_binding w ON w.scope=r.scope AND w.owner_hash=r.owner_hash
 WHERE r.scope=o.scope AND r.owner_hash=o.owner_hash AND r.request_id=o.request_id AND r.state='pending'
 AND r.expires_ms>? AND s.revoked=0 AND s.expires_ms>? AND w.active=1 AND w.generation=o.generation AND w.expires_ms>?)
 RETURNING event_id,lease_id,attempts`,token,now+2000,scope,hash,id,now,now,now,now,now);
const settle=(id,token)=>run("UPDATE wake_outbox SET state='delivered',lease_id=NULL,lease_until=NULL WHERE scope=? AND owner_hash=? AND request_id=? AND state='leased' AND lease_id=? AND lease_until>?",scope,hash,id,token,now).changes;
let a=await submit('1');assert.equal(out(a.id).state,'pending');assert.equal(count(),1);
const originalEvent=out(a.id).event_id;
// A rejected nonce or conflicting submit does not create an event; replay is idempotent.
assert.equal((await post('/api/requests',{...a.body,submission_id:'2'.repeat(32),nonce:'f'.repeat(32)})).status,409);
assert.equal(count(),1);assert.equal((await post('/api/requests',a.body)).status,200);assert.equal(count(),1);
// Crash after durable commit before first outbound send: reopen, recover same identity.
reopen();const first=lease(a.id,'lease-first');assert.equal(first.event_id,originalEvent);assert.equal(first.attempts,1);
assert.equal(lease(a.id,'lease-competing'),undefined);
// Crash after a mock callback received but before receipt persisted: recover only after lease expiry.
const deliveries=[first.event_id];reopen();assert.equal(lease(a.id,'lease-too-early'),undefined);now+=2001;
const second=lease(a.id,'lease-recovery');assert.equal(second.event_id,originalEvent);assert.equal(second.attempts,2);
deliveries.push(second.event_id);assert.equal(new Set(deliveries).size,1);
assert.equal(Number(settle(a.id,'lease-first')),0);assert.equal(Number(settle(a.id,'lease-recovery')),1);assert.equal(lease(a.id,'lease-after-delivery'),undefined);
assert.equal((await claim(a.id)).length,1);assert.equal((await claim(a.id)).length,0);
await cancel(a.id);
// Cancel wins before delayed webhook claim; terminal request never claims newer work.
const b=await submit('3');assert.ok(lease(b.id,'lease-before-stop'));await cancel(b.id);
assert.deepEqual(await claim(b.id),[]);now+=2001;
assert.equal(lease(b.id,'lease-after-stop'),undefined);
// No active subscription means no wake row even with a valid manual request; no retrospective replay.
run('UPDATE wake_binding SET active=0 WHERE scope=?',scope);const c=await submit('4');assert.equal(out(c.id),undefined);
run('UPDATE wake_binding SET active=1 WHERE scope=?',scope);assert.equal(lease(c.id,'lease-manual'),undefined);assert.deepEqual(await claim(b.id),[]);assert.equal((await claim(c.id)).length,1);await cancel(c.id);
const d=await submit('5');assert.ok(out(d.id));now=Number(env.GENERIC_EXPIRES_MS)+1;
assert.equal(lease(d.id,'lease-expired'),undefined);
const expired=await post('/mcp',{jsonrpc:'2.0',id:1,method:'tools/call',params:{name:'claim_pending_generic',arguments:{request_id:d.id}}},false);
const expiredResult=await expired.json();assert.ok(expiredResult.error || (expiredResult.result?.structuredContent?.requests??[]).length===0);
assert.equal(networkCalls,0);
console.log('PASS actual v25 request insert + atomic trigger outbox, guarded zero-row/replay, crash/reopen before send, crash after mock receipt, stable ID, lease CAS, Stop/expiry, manual no retrospective wake; no network or model calls.');
} finally {db.close();fs.rmSync(dir,{recursive:true,force:true});}
