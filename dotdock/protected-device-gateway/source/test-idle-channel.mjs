import assert from 'node:assert/strict';import {DatabaseSync} from 'node:sqlite';import {readFileSync,readdirSync} from 'node:fs';import {randomBytes,createHmac,createHash,hkdfSync,createDecipheriv} from 'node:crypto';
const app=(await import(process.argv[2]||'./entry.mjs')).default;import {ownerScope} from './identity.mjs';import {deviceOffer,derive} from './deps/pairing-ecdh.mjs';import {deviceConfirmationProof} from './deps/site/pairing-crypto.mjs';
const db=new DatabaseSync(':memory:');for(const f of readdirSync('drizzle').sort())db.exec(readFileSync('drizzle/'+f,'utf8'));
function run(x){const s=db.prepare(x.sql),before=Number(db.prepare('SELECT total_changes() AS n').get().n);if(/^\s*SELECT/i.test(x.sql)||/\bRETURNING\b/i.test(x.sql)){const results=s.all(...x.args);return {results,meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}s.run(...x.args);return {meta:{changes:Number(db.prepare('SELECT total_changes() AS n').get().n)-before}}}
const D1={prepare(sql){return{bind(...args){return{sql,args,first:async()=>db.prepare(sql).get(...args),all:async()=>({results:db.prepare(sql).all(...args)}),run:async()=>run({sql,args})}}}},batch:async stmts=>{db.exec('BEGIN IMMEDIATE');try{const r=stmts.map(run);db.exec('COMMIT');return r}catch(e){db.exec('ROLLBACK');throw e}}};
const rnd=n=>randomBytes(n).toString('hex'),origin='https://fixture-protected.chatgpt.site';
const env={DB:D1,DD_ORIGIN:origin,DD_OWNER_SECRET:rnd(32),DD_WRAP:rnd(32),DD_OWNER_EMAIL:'fixture@example.invalid',DD_GATEWAY_MODE:'locked'};
const subject='fixture-owner',owner=await ownerScope(subject,env.DD_OWNER_SECRET,origin);
function post(path,a,access='none',to=origin){const b=JSON.stringify(a),headers={'content-type':'application/json','content-length':String(Buffer.byteLength(b))};
 if(access!=='none'){headers['oai-authenticated-user-id']=access==='owner'?subject:'other';headers['oai-authenticated-user-email']=access==='owner'?env.DD_OWNER_EMAIL:'other@example.invalid';if(path!=='/mcp'){headers.origin=origin;headers['sec-fetch-site']='same-origin'}}
 return app.fetch(new Request(to+path,{method:'POST',body:b,headers}),env)}
const mcp=async(name,args={},access='owner')=>post('/mcp',{jsonrpc:'2.0',id:1,method:'tools/call',params:{name,arguments:args}},access);
const parse=async r=>JSON.parse((await r.json()).result.content[0].text);
assert.equal((await mcp('get_owner_binding')).status,403);
env.DD_GATEWAY_MODE='bootstrap';assert.deepEqual((await (await post('/mcp',{jsonrpc:'2.0',id:1,method:'server/discover'},'owner')).json()).result.supportedVersions,['2026-07-28']);assert.equal((await mcp('get_owner_binding',{},'other')).status,403);assert.equal((await mcp('get_owner_binding',{},'none')).status,403);assert.equal((await parse(await mcp('get_owner_binding'))).owner_scope,owner);
assert.equal((await post('/durable/owner/pair/begin',{},'owner')).status,403);
env.DD_GATEWAY_MODE='active';env.DD_OWNER_SCOPE=owner;
const d=deviceOffer(),box=d.qr.pairId;assert.equal((await post('/durable/owner/pair/begin',{offer:d.qr},'none')).status,403);assert.equal((await post('/durable/owner/pair/begin',{offer:d.qr},'other')).status,403);
const begin=await post('/durable/owner/pair/begin',{offer:d.qr},'owner');assert.equal(begin.status,200);const p=await begin.json(),keys=derive(d.privateKey,'device',d.qr,p.response);
assert.equal((await post('/durable/owner/pair/confirm',{box,code:p.code},'owner')).status,200);
assert.equal((await (await post('/durable/device/pair/confirm',{pair_id:box,proof:await deviceConfirmationProof(keys.keys.reader.toString('hex'),box,keys.transcriptHash,keys.sas)})).json()).phase,'active');
const active=db.prepare('SELECT revision FROM durable_link WHERE box=?').get(box);
assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);
env.DD_ATTESTED_BOX=box;env.DD_ATTESTED_REVISION=String(active.revision);env.DD_HARDWARE_ATTESTATION_DIGEST=rnd(32);
assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);env.DD_WORK_CONSENT_DIGEST=rnd(32);assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);env.DD_WORK_PROJECTS_JSON=JSON.stringify(["DotDock","ExampleProject"]);
assert.equal((await parse(await mcp('enable_protected_work_feed',{box}))).scope,'dotdock-project-work-only-v1');

import {IdleAction,IdlePublic,validIdlePayload} from './idle-schema.mjs';
import {idleReadText,idleReceiptText} from './idle-channel.mjs';
const row=()=>db.prepare('SELECT * FROM durable_link WHERE box=?').get(box);
const sign=(k,t)=>createHmac('sha256',k).update(t).digest('hex');
const read=(last=0,ts=Date.now())=>{const a={box,ts,nonce:rnd(16),last};a.proof=sign(keys.keys.reader,idleReadText(origin,row(),a));return a};
const grant=(category,access='owner')=>mcp('enable_protected_idle_category',{box,category},access);
const revoke=category=>mcp('revoke_protected_idle_category',{box,category});
const publish=cards=>mcp('publish_protected_idle_cards',{box,cards});
const fetchIdle=a=>post('/durable/device/idle/read',a);
const tools=async()=> (await (await post('/mcp',{jsonrpc:'2.0',id:1,method:'tools/list'},'owner')).json()).result.tools.map(x=>x.name);
assert(!(await tools()).includes('enable_protected_idle_category'));
assert.equal((await grant(IdleAction)).status,403);assert.equal((await fetchIdle(read())).status,403);
env.DD_IDLE_FEED_ENABLED='1';env.DD_IDLE_ACTION_CONSENT_DIGEST=env.DD_WORK_CONSENT_DIGEST;
assert.equal((await grant(IdleAction)).status,403);assert(!(await tools()).includes('enable_protected_idle_category'));
env.DD_IDLE_ACTION_CONSENT_DIGEST=rnd(32);assert((await tools()).includes('enable_protected_idle_category'));
assert.equal((await grant(IdleAction,'other')).status,403);assert.equal((await grant(IdlePublic)).status,403);
assert.equal((await fetchIdle(read())).status,403);assert((await parse(await grant(IdleAction))).grant_id);
assert.equal((await grant(IdleAction)).status,403);assert.equal((await fetchIdle(read())).status,404);
const day=86400000,at=Date.now(),today=Math.floor(at/day)*day;
const days=Array.from({length:7},(_,i)=>{const t=today-(6-i)*day;return {date:new Date(t).toISOString().slice(0,10),start_ms:t,end_ms:t+day,opened:i===0?null:i===1?0:i,closed:i===0?null:i===1?0:i-1}});
const trend={id:'0123456789abcdef',kind:'trend',observed_ms:at-5000,expires_ms:at+100000,metric:'action-lifecycle',tz:'UTC',days};
// If run within first 5s after midnight, use current observed timestamp.
trend.observed_ms=Math.max(today,trend.observed_ms);
const headline={id:'0123456789abcdea',kind:'headline',observed_ms:at-2000,expires_ms:at+120000,topic:'making',headline:'Synthetic public hardware release',why:'A synthetic fixture',publisher:'Fixture Journal',published_ms:at-10000};
const idea={id:'0123456789abcdeb',kind:'idea',observed_ms:at-2000,expires_ms:at+120000,topic:'making',title:'Synthetic idea',detail:'Try a synthetic part fit check'};
const recorded={...trend,id:'0123456789abcdec',metric:'recorded-work-completions',days:days.map(d=>({...d,opened:null}))};
const openNow={id:'0123456789abcded',kind:'metric',metric:'open-user-actions',observed_ms:at-1000,expires_ms:at+100000,value:0};
const pack=(...cards)=>({version:1,cards});
assert(validIdlePayload(pack(trend,recorded,openNow),at,1,[]));
assert(!validIdlePayload(pack(recorded),at,2,['making'])&&!validIdlePayload(pack(openNow),at,2,['making']));
assert(!validIdlePayload(pack({...recorded,days:recorded.days.map((d,i)=>i===1?{...d,opened:0}:d)}),at,1,[]));
assert(!validIdlePayload(pack(recorded,{...recorded,id:'0123456789abcdee'}),at,1,[]));
for(const value of [null,-1,10000,1.5])assert(!validIdlePayload(pack({...openNow,value}),at,1,[]));
assert(!validIdlePayload(pack({...openNow,private_title:'denied'}),at,1,[]));
assert(!validIdlePayload(pack(openNow,{...openNow,id:'0123456789abcdee'}),at,1,[]));
assert.equal((await publish(pack(headline))).status,403);
assert.equal((await publish(pack({...trend,private_title:'denied'}))).status,403);
assert.equal((await publish(pack({...trend,days:days.map((x,i)=>i===1?{...x,closed:null}:x)}))).status,403);
assert.equal((await publish(pack({...trend,expires_ms:at-1}))).status,403);
assert.equal((await publish({...pack(trend),unknown:true})).status,403);
const first=await parse(await publish(pack(trend)));assert(first.published);
const stored=db.prepare('SELECT wire FROM protected_idle_view WHERE box=?').get(box).wire;
assert(!stored.includes('action-lifecycle')&&!stored.includes('opened'));
const exactRead=read();const rec=await fetchIdle(exactRead);assert.equal(rec.status,200);
const outer=await rec.json(),f=JSON.parse(outer.wire);assert.equal(f.length,12);
const digest=createHash('sha256').update(outer.wire).digest('hex');
assert.equal(outer.proof,sign(keys.keys.reader,idleReceiptText(origin,row(),exactRead,f[6],digest)));
const aesKey=hkdfSync('sha256',keys.keys.status,Buffer.alloc(0),Buffer.from('dotdock/idle/v1'),32);
function decrypt(meta){
 const aes=createDecipheriv('aes-256-gcm',aesKey,Buffer.from(meta[9],'hex'));
 aes.setAAD(Buffer.from(JSON.stringify(meta.slice(0,9))));aes.setAuthTag(Buffer.from(meta[11],'hex'));
 return JSON.parse(Buffer.concat([aes.update(Buffer.from(meta[10],'hex')),aes.final()]).toString('utf8'))
}
assert.deepEqual(decrypt(f),pack(trend));
for(const i of [1,2,3,4,5,6,7,8,9,10,11]){const bad=f.slice();bad[i]=typeof bad[i]==='number'?bad[i]+1:bad[i].replace(/^./,bad[i][0]==='a'?'b':'a');assert.throws(()=>decrypt(bad))}
assert.equal((await fetchIdle(exactRead)).status,403);
assert.equal((await fetchIdle({...read(),proof:'0'.repeat(64)})).status,403);
assert.equal((await fetchIdle({...read(),last:999999})).status,403);
assert.equal((await fetchIdle(read(0,at-60000))).status,403);
assert.equal((await post('/durable/device/idle/read',read(),'owner')).status,403);
assert.equal((await post('/durable/device/idle/read',read(),'none','https://wrong.chatgpt.site')).status,403);
// Restore after actual shared floor advancement: preserve timestamp/expiry and card data.
const rr=read(first.seq),rest=await fetchIdle(rr);assert.equal(rest.status,200);
const re=await rest.json(),rf=JSON.parse(re.wire);assert(rf[6]>first.seq);
assert.deepEqual(rf.slice(7,9),f.slice(7,9));assert.deepEqual(decrypt(rf),pack(trend));
assert.notEqual(re.proof,outer.proof);
// A concurrent normal publication wins global CAS; no stale restore.
const normalBatch=D1.batch;let injected=false;
D1.batch=async stmts=>{if(!injected&&stmts[0].sql.startsWith('UPDATE durable_link SET seq=')){injected=true;db.prepare('UPDATE durable_link SET seq=seq+1 WHERE box=?').run(box)}return normalBatch(stmts)};
assert.equal((await fetchIdle(read(rf[6]))).status,403);assert(injected);D1.batch=normalBatch;
assert.equal(db.prepare('SELECT seq FROM protected_idle_view WHERE box=?').get(box).seq,rf[6]);
// Add separate public scope, exact enum topics only, old combined view erased.
env.DD_IDLE_PUBLIC_CONSENT_DIGEST=rnd(32);env.DD_IDLE_PUBLIC_TOPICS='making,private';
assert.equal((await grant(IdlePublic)).status,403);
env.DD_IDLE_PUBLIC_TOPICS='making';const pg=await parse(await grant(IdlePublic));assert(pg.grant_id);
assert.equal((await fetchIdle(read())).status,404);
assert.equal((await publish(pack({...headline,topic:'sports'}))).status,403);
assert.equal((await publish(pack({...headline,why:'Visit https://fixture.invalid'}))).status,403);
assert.equal((await publish(pack({...idea,detail:'API key: 123456'}))).status,403);
assert.equal((await publish(pack(headline,{...headline,id:'abcdef0123456789'}))).status,403);
const both=await parse(await publish(pack(trend,recorded,openNow,headline,idea)));assert(both.published);
const mixed=await fetchIdle(read());assert.equal(mixed.status,200);assert.deepEqual(decrypt(JSON.parse((await mixed.json()).wire)),pack(trend,recorded,openNow,headline,idea));
assert.equal((await publish(pack(trend,recorded,{...openNow,observed_ms:openNow.observed_ms-1},headline,idea))).status,403);
assert.equal((await publish(pack(trend,{...recorded,id:trend.id},openNow))).status,403);
assert((await parse(await publish(pack(trend,recorded,{...openNow,observed_ms:openNow.observed_ms+1,value:2},headline,idea)))).published);
assert.equal((await publish(pack({...trend,observed_ms:trend.observed_ms-1},headline,idea))).status,403);
assert.equal((await publish(pack(trend,{...headline,observed_ms:headline.observed_ms+1},idea))).status,403);
// Host evidence withdrawn denies read/publish; explicit owner can revoke despite that.
delete env.DD_IDLE_PUBLIC_CONSENT_DIGEST;
assert.equal((await fetchIdle(read())).status,403);assert.equal((await publish(pack(trend))).status,403);
assert((await parse(await revoke(IdlePublic))).revoked);
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_idle_view').get().n,0);
assert.equal((await publish(pack(idea))).status,403);assert((await parse(await publish(pack(trend)))).published);
assert.equal((await fetchIdle(read())).status,200);
db.prepare('UPDATE protected_idle_view SET expires=? WHERE box=?').run(Date.now()-1,box);
assert.equal((await fetchIdle(read())).status,404);assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_idle_view').get().n,0);
assert((await parse(await publish(pack(trend)))).published);
// A concurrent revoke after encrypted selection/receipt calculation but
// before final response must prevent the stale ciphertext from escaping.
const normalPrepare=D1.prepare;let revokedDuringRead=false;
D1.prepare=function(sql){if(!revokedDuringRead&&sql.startsWith('SELECT seq FROM protected_idle_view')){revokedDuringRead=true;db.prepare('UPDATE protected_idle_grant SET mask=0 WHERE box=?').run(box);db.prepare('DELETE FROM protected_idle_view WHERE box=?').run(box)}return normalPrepare.call(this,sql)};
assert.equal((await fetchIdle(read())).status,403);assert(revokedDuringRead);D1.prepare=normalPrepare;
assert((await parse(await grant(IdleAction))).grant_id);
assert((await parse(await publish(pack(trend)))).published);
// Competing global sequence publication wins instead of overwriting.
let pubRace=false;D1.batch=async stmts=>{if(!pubRace&&stmts[0].sql.startsWith('UPDATE durable_link SET seq=')){pubRace=true;db.prepare('UPDATE durable_link SET seq=seq+1 WHERE box=?').run(box)}return normalBatch(stmts)};
assert.equal((await publish(pack(trend))).status,403);assert(pubRace);D1.batch=normalBatch;
env.DD_HARDWARE_ATTESTATION_DIGEST=rnd(32);assert.equal((await fetchIdle(read())).status,403);assert.equal((await publish(pack(trend))).status,403);
assert.equal((await post('/durable/owner/revoke',{box},'owner')).status,200);
assert.equal(db.prepare('SELECT mask FROM protected_idle_grant WHERE box=?').get(box).mask,0);
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_idle_view').get().n,0);assert.equal((await fetchIdle(read())).status,403);
// Calendar DST boundaries: actual PT midnight, 25-hour fall back day.
const ptDays=Array.from({length:7},(_,i)=>{const d='2026-10-'+String(28+i).padStart(2,'0');const t=Date.UTC(2026,9,28+i, i<=4?7:8);const end=Date.UTC(2026,9,29+i, i<4?7:8);return {date:new Date(t).toISOString().slice(0,10),start_ms:t,end_ms:end,opened:i?0:null,closed:i?0:null}});
const ptObserved=Date.UTC(2026,10,3,12);const dst={...trend,tz:'PT',observed_ms:ptObserved,expires_ms:ptObserved+60000,days:ptDays};
assert(validIdlePayload(pack(dst),ptObserved,1,[]));assert.equal(ptDays[4].end_ms-ptDays[4].start_ms,25*3600000);
assert(!validIdlePayload(pack({...dst,tz:'UTC'}),ptObserved,1,[]));
const springObserved=Date.UTC(2026,2,10,12);
const springDays=Array.from({length:7},(_,i)=>{const t=Date.UTC(2026,2,4+i,i<=4?8:7),end=Date.UTC(2026,2,5+i,i<4?8:7);return {date:new Date(t).toISOString().slice(0,10),start_ms:t,end_ms:end,opened:i?0:null,closed:i?0:null}});
assert(validIdlePayload(pack({...trend,tz:'America/Los_Angeles',observed_ms:springObserved,expires_ms:springObserved+60000,days:springDays}),springObserved,1,[]));assert.equal(springDays[4].end_ms-springDays[4].start_ms,23*3600000);
for(const bad of [
 {...trend,tz:'Private/Unsupported'}, {...trend,observed_ms:at+1000}, {...trend,expires_ms:trend.observed_ms+7200001},
 {...trend,days:days.map((d,i)=>i===1?{...d,opened:-1}:d)}, {...trend,days:days.map((d,i)=>i===1?{...d,opened:10000}:d)},
 {...trend,days:days.map((d,i)=>i===2?{...d,date:'2026-02-30'}:d)}, {...trend,days:days.map((d,i)=>i===3?{...d,end_ms:d.end_ms+1000}:d)},
 {...trend,days:days.map((d,i)=>i===3?{...d,opened:1.1}:d)}, {...trend,days:days.slice(1)}
])assert(!validIdlePayload(pack(bad),at,1,[]));
for(const bad of [
 {...headline,published_ms:at+1},{...headline,published_ms:headline.observed_ms-86400001},{...headline,expires_ms:headline.observed_ms+43200001},
 {...headline,headline:'x'.repeat(101)},{...headline,why:'Synthetic\u202e bidi'},{...headline,why:'Synthetic\u0000 control'},
 {...headline,publisher:'fixture@example.invalid'},{...headline,why:'Bearer: synthetic'},{...headline,why:'0123456789abcdef0123456789abcdef'},
 {...headline,topic:'health'},{...headline,why:' Synthetic padding'}
])assert(!validIdlePayload(pack(bad),at,2,['making']));
assert(!validIdlePayload(pack(trend,{...trend,id:'abcdef0123456789'}),at,1,[]));
assert(validIdlePayload(pack(),at,3,['making']));
console.log('PASS idle route default deny, separately authorized categories/topics, strict schema, AES-GCM/HKDF and nonce receipts, replay/tamper/origin/clock, shared restore CAS, stale publish, host withdrawal, category and unlink erase, exact null/zero/DST');
