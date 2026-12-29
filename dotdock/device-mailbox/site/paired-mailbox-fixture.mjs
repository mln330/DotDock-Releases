import assert from 'node:assert/strict';import {spawnSync} from 'node:child_process';import fs from 'node:fs';import {DatabaseSync} from 'node:sqlite';import {createHash,createHmac,randomBytes} from 'node:crypto';
const {default:worker}=await import(process.env.DD_BUNDLED_WORKER||'./worker.mjs');import {deviceOffer,derive} from '../pairing-ecdh.mjs';import {deviceConfirmationProof} from './pairing-crypto.mjs';import {open} from '../opaque-status.mjs';
const db=new DatabaseSync(':memory:');for(const p of ['0000_mailbox','0001_pairing','0002_pairing_response','0003_paired_event_outbox','0004_paired_event_dispatch'])db.exec(fs.readFileSync(new URL('./drizzle/'+p+'.sql',import.meta.url),'utf8'));
let hook=null;const DB={
 prepare(sql){return {bind(...a){return {sql,a,first:async()=>db.prepare(sql).get(...a),run:async()=>{if(hook)hook(sql);return {meta:{changes:Number(db.prepare(sql).run(...a).changes)}};}}}}},
 async batch(stmts){db.exec('BEGIN IMMEDIATE');try{const result=stmts.map(x=>{if(hook)hook(x.sql);return {meta:{changes:Number(db.prepare(x.sql).run(...x.a).changes)}};});db.exec('COMMIT');return result;}catch(e){db.exec('ROLLBACK');throw e;}}
};
const origin='https://test.example',scope='d'.repeat(32),owner='fixture-owner',ownerHash=createHash('sha256').update('dotdock/single-site/owner/v1:'+scope+':'+owner).digest('hex');
const env={DD_MODE:'synthetic',DD_SCOPE:scope,DD_ORIGIN:origin,DD_EXPIRES:String(Date.now()+900000),DD_OWNER_HASH:ownerHash,DD_PAIR_WRAP:randomBytes(32).toString('hex'),DD_PAIR_MODE:'synthetic',DB};
const send=(path,payload,who)=>worker.fetch(new Request(origin+path,{method:'POST',headers:{'content-type':'application/json',...(who?{'oai-authenticated-user-id':who}:{})},body:JSON.stringify(payload)}),env);
const rpc=async(name,args,who=owner)=>{const r=await send('/mcp',{jsonrpc:'2.0',id:1,method:'tools/call',params:{name,arguments:args}},who);return {status:r.status,p:await r.json()};};
const tool=async(name,args)=>{const r=await rpc(name,args);assert.equal(r.status,200);assert(!r.p.error,JSON.stringify(r.p.error));return JSON.parse(r.p.result.content[0].text);};
async function pair(){const d=deviceOffer(),box=d.qr.pairId,o=await tool('begin_synthetic_pairing',{offer:d.qr});const q=await(await send('/device/pair/response',{pair_id:box})).json(),k=derive(d.privateKey,'device',d.qr,q);assert.equal(k.sas,o.compare_code);const proof=await deviceConfirmationProof(k.keys.reader.toString('hex'),box,k.transcriptHash,k.sas);assert.equal((await(await send('/device/pair/confirm',{pair_id:box,proof})).json()).phase,'pending');assert.equal((await tool('confirm_synthetic_pairing',{pair_id:box,code:k.sas})).phase,'active');return {box,keys:k.keys};}
function body(k,kind,sample=1,box=k.box,ts=Date.now(),nonce=randomBytes(16).toString('hex')){const message=kind+'\n'+box+'\n'+ts+'\n'+nonce+(kind==='request'?'\n'+sample:'');return {box,ts,nonce,proof:createHmac('sha256',k.keys.reader).update(message).digest('hex'),...(kind==='request'?{sample}:{})};}
async function read(k,last,expect,requestId){const r=await send('/device/read',body(k,'read'));assert.equal(r.status,200);const raw=await r.text(),a=JSON.parse(raw);const e={version:a[0],box:a[1],seq:a[2],issued:a[3],expires:a[4],iv:a[5],cipher:a[6],tag:a[7]};const plain=JSON.parse(open(k.keys,e,Date.now(),last));assert.equal(plain.title,expect);assert.equal(plain.view_id,'qa-'+requestId);assert(!raw.includes(expect));assert.throws(()=>open(k.keys,e,Date.now(),e.seq));return {raw,e};}
async function request(k,s){const r=await send('/device/request',body(k,'request',s));assert.equal(r.status,202);const id=(await r.json()).request_id;assert.match(id,/^[a-f0-9]{32}$/);return id;}
async function claimPublish(k,id){const a=await tool('claim_paired_synthetic_request',{box:k.box,request_id:id});assert.equal(a.request_id,id);assert.equal(a.box,k.box);const p=await tool('publish_paired_synthetic_reply',{box:k.box,request_id:id});assert.equal(p.request_id,id);assert.equal(p.box,k.box);return p;}
const list=await(await send('/mcp',{jsonrpc:'2.0',id:1,method:'tools/list'},owner)).json();assert(list.result.tools.some(t=>t.name==='claim_paired_synthetic_request'));assert(!list.result.tools.some(t=>t.name==='publish_public_synthetic_dashboard'));
assert((await rpc('publish_public_synthetic_dashboard',{sample:1})).p.error); // no fixed-key fallback while paired mode is enabled
const a=await pair(),b=await pair();assert.notEqual(a.box,b.box);assert.equal((await send('/device/read',body(a,'read',1,b.box))).status,403);assert.equal((await send('/device/request',body(a,'request',1,b.box))).status,403);assert.equal((await send('/device/request',body(a,'request',1,a.box,Date.now()-31000))).status,403);
const initial=body(a,'request',1),r=await send('/device/request',initial);assert.equal(r.status,202);const id=(await r.json()).request_id;assert.equal((await send('/device/request',initial)).status,403);assert.equal((await rpc('claim_paired_synthetic_request',{box:a.box,request_id:id},'wrong')).status,401);assert((await rpc('claim_paired_synthetic_request',{box:b.box,request_id:id})).p.error);assert((await rpc('publish_paired_synthetic_reply',{box:a.box,request_id:id})).p.error);
const p1=await claimPublish(a,id);assert.equal(p1.seq,1);const a1=await read(a,0,'Secure device test A',id);assert.equal(createHash('sha256').update(a1.raw).digest('hex'),p1.digest);assert.throws(()=>open(b.keys,a1.e,Date.now(),0));
const non=body(a,'read');assert.equal((await send('/device/read',non)).status,200);assert.equal((await send('/device/read',non)).status,403);assert.equal((await send('/device/read',body(b,'read'))).status,404);
const id2=await request(a,2);const p2=await claimPublish(a,id2);assert.equal(p2.seq,2);const a2=await read(a,1,'Secure device test B',id2);assert.notEqual(a2.raw,a1.raw);assert.equal(createHash('sha256').update(a2.raw).digest('hex'),p2.digest);assert((await rpc('publish_paired_synthetic_reply',{box:a.box,request_id:id2})).p.error);
const bid=await request(b,1);const bp=await claimPublish(b,bid);assert.equal(bp.seq,1);await read(b,0,'Secure device test A',bid);assert.equal((await tool('get_paired_synthetic_receipt',{box:a.box})).seq,2);
const bid2=await request(b,2);await tool('claim_paired_synthetic_request',{box:b.box,request_id:bid2});await tool('revoke_synthetic_pairing',{pair_id:b.box});assert((await rpc('publish_paired_synthetic_reply',{box:b.box,request_id:bid2})).p.error);assert.equal((await send('/device/read',body(b,'read'))).status,403);assert.equal((await send('/device/request',body(b,'request',1))).status,403);
// Simulate revoke after an authenticated device's key read, before its nonce insert.
hook=(sql)=>{if(sql.startsWith('INSERT OR IGNORE INTO nonce')){db.prepare("UPDATE pairing SET phase='revoked',sealed='' WHERE pair_id=?").run(a.box);hook=null;}};assert.equal((await send('/device/request',body(a,'request',1))).status,403);assert.equal((await send('/device/read',body(a,'read'))).status,403);
console.log('PASS paired mailbox: device-generated enrollment, two boxes, two exact encrypted views, wrong owner/key/box, stale timestamp, replay, sequence isolation, revoked and concurrent revocation denied. No fixed-key fallback.');

// Synthetic event reservation fixture. Direct fixture-only SQL creates the arm;
// production subscribe verification and actual signed callback remain unwired.
const c=await pair(),d=await pair();env.DD_PAIR_EVENT_MODE='synthetic_one_request';
const count=(box,table)=>db.prepare('SELECT count(*) AS n FROM '+table+' WHERE box=?').get(box).n;
assert.equal((await send('/device/request',body(c,'request',1))).status,403);
assert.equal(count(c.box,'request'),0);assert.equal(count(c.box,'paired_event_outbox'),0);
const arm=(box,verified,expires,who=ownerHash)=>db.prepare("INSERT INTO paired_event_arm(scope,owner_scope,box,subscription_id,verified_ms,expires,state) VALUES(?,?,?,?,?,?,'armed')").run(scope,who,box,'fixture-subscription',verified,expires);
const tm=Date.now();arm(c.box,tm+60000,tm+90000);assert.equal((await send('/device/request',body(c,'request',1))).status,403);assert.equal(count(c.box,'request'),0);
db.prepare('UPDATE paired_event_arm SET verified_ms=?,expires=? WHERE box=?').run(tm-100,tm-1,c.box);assert.equal((await send('/device/request',body(c,'request',1))).status,403);
db.prepare('UPDATE paired_event_arm SET expires=? WHERE box=?').run(tm+90000,c.box);
const cr=await request(c,1);const out=db.prepare('SELECT * FROM paired_event_outbox WHERE box=?').get(c.box);
assert.equal(out.request_id,cr);assert.equal(out.scope,scope);assert.equal(out.owner_scope,ownerHash);assert.equal(out.state,'pending');assert.match(out.event_id,/^evt_[a-f0-9]{32}$/);assert(out.expires<=tm+90000);
assert.equal(db.prepare('SELECT state FROM paired_event_arm WHERE box=?').get(c.box).state,'queued');
assert.equal((await send('/device/request',body(c,'request',2))).status,403);assert.equal(count(c.box,'paired_event_outbox'),1);
assert.equal(count(d.box,'paired_event_outbox'),0);assert.equal((await send('/device/request',body(d,'request',1))).status,403);
arm(d.box,tm-100,tm+90000,'e'.repeat(64));assert.equal((await send('/device/request',body(d,'request',1))).status,403);
arm(d.box,tm-100,tm+90000);
const two=await Promise.all([send('/device/request',body(d,'request',1)),send('/device/request',body(d,'request',2))]);assert.deepEqual(two.map(x=>x.status).sort(),[202,403]);assert.equal(count(d.box,'paired_event_outbox'),1);assert.equal(count(d.box,'request'),1);
assert.equal(count(c.box,'paired_event_outbox'),1);
// Even if an administrative mistake re-arms a used subscription, the unique
// outbox row fails the transaction. A completed earlier request is preserved.
assert((await rpc('claim_paired_synthetic_request',{box:c.box,request_id:cr})).p.error);
db.prepare("UPDATE request SET state='complete' WHERE box=? AND request_id=?").run(c.box,cr);
db.prepare("UPDATE paired_event_arm SET state='armed' WHERE box=?").run(c.box);
assert.equal((await send('/device/request',body(c,'request',2))).status,403);
assert.equal(db.prepare('SELECT request_id FROM request WHERE box=?').get(c.box).request_id,cr);
assert.equal(db.prepare('SELECT request_id FROM paired_event_outbox WHERE box=?').get(c.box).request_id,cr);
const e=await pair();arm(e.box,tm-100,tm+90000);
hook=(sql)=>{if(sql.startsWith('INSERT INTO request')){db.prepare("UPDATE pairing SET phase='revoked',sealed='' WHERE pair_id=?").run(e.box);hook=null;}};
assert.equal((await send('/device/request',body(e,'request',1))).status,403);
assert.equal(count(e.box,'request'),0);assert.equal(count(e.box,'paired_event_outbox'),0);
console.log('PASS paired synthetic outbox: no arm/expired/future/wrong owner rejected; exact active box and atomic one-event reservation; racing requests cannot double wake; no external callback implemented.');

// Simulated full provider subscription -> exact paired event -> Dot claim ->
// encrypted reply. This exercises the actual bundled Worker HTTP handlers,
// real SQLite and independent HMAC; the callback itself is NOT live TLS.
const f=await pair();env.DD_PAIR_EVENT_BOX=f.box;env.DD_PAIR_EVENT_WRAP=randomBytes(32).toString('hex');const helper=randomBytes(32);env.DD_PAIR_EVENT_HELPER_KEY=helper.toString('hex');env.DD_PAIR_EVENT_EXPIRES=String(Date.now()+110000);
const providerKey=randomBytes(32),delivery={mode:'webhook',url:'https://connectors.api.openai.com/events/fixture',secret:'whsec_'+providerKey.toString('base64')};
const eventRpc=async(method,params,who=owner)=>{const r=await send('/mcp',{jsonrpc:'2.0',id:1,method,params},who);return {status:r.status,p:await r.json()}};
assert.equal((await eventRpc('events/list',{},'wrong')).status,401);
assert((await eventRpc('events/list',{})).p.result.events.some(e=>e.name==='dotdock.request_ready'));
function helperBody(op,receipt,nonce=randomBytes(16).toString('hex')){const ts=Date.now(),tail=receipt?'\n'+createHash('sha256').update(JSON.stringify([receipt.raw,receipt.tag])).digest('hex'):'';return {box:f.box,ts,nonce,proof:createHmac('sha256',helper).update('dd-paired-helper-v1\n'+op+'\n'+f.box+'\n'+ts+'\n'+nonce+tail).digest('hex'),...(receipt?{receipt}:{})};}
async function pullJob(){for(let i=0;i<8;i++){const r=await send('/device/event/pull',helperBody('pull'));assert.equal(r.status,200);const v=await r.json();if(v.state==='leased')return v.job;await new Promise(r=>setTimeout(r,20));}throw Error('No job');}
const subscribe=eventRpc('events/subscribe',{name:'dotdock.request_ready',arguments:{},delivery});
function callback(job){assert.equal(job.tag,createHmac('sha256',helper).update('dd-paired-job-v1\0'+job.raw).digest('hex'));const p=JSON.parse(job.raw),h=p.headers,b=Buffer.from(p.bodyB64,'base64');assert.equal(h['webhook-signature'],'v1,'+createHmac('sha256',providerKey).update(h['webhook-id']+'.'+h['webhook-timestamp']+'.').update(b).digest('base64'));assert(!job.raw.includes(delivery.secret));return {p,body:JSON.parse(b)};}
function fixtureReceipt(job,body){const p=JSON.parse(job.raw);if(process.env.DD_NATIVE_JOB_FIXTURE){const n=spawnSync(process.env.DD_NATIVE_JOB_FIXTURE,[],{input:JSON.stringify(job)+'\n'+JSON.stringify({owner:p.owner,scope:p.scope,box:p.box,key:helper.toString('hex'),now:Date.now()})+'\n',encoding:'utf8'});assert.equal(n.status,0,n.stderr);return JSON.parse(n.stdout);}
const raw=JSON.stringify({version:1,owner:p.owner,scope:p.scope,box:p.box,id:p.id,nonce:p.nonce,expires:p.expires,status:200,contentType:'application/json',bodyB64:Buffer.from(JSON.stringify(body)).toString('base64')});return {raw,tag:createHmac('sha256',helper).update('dd-paired-receipt-v1\0'+raw).digest('hex')};}
const cj=await pullJob(),cv=callback(cj);assert.equal(cv.body.type,'verification');
const bad=helperBody('pull');bad.proof='0'.repeat(64);assert.equal((await send('/device/event/pull',bad)).status,403);const duplicate=helperBody('pull');assert.equal((await send('/device/event/pull',duplicate)).status,200);assert.equal((await send('/device/event/pull',duplicate)).status,403);
const crp=fixtureReceipt(cj,{challenge:cv.body.challenge});assert.equal((await send('/device/event/receipt',helperBody('receipt',crp))).status,200);const sr=await subscribe;assert.equal(sr.status,200);assert(sr.p.result.id);
const requestId=await request(f,2);assert((await rpc('claim_paired_synthetic_request',{box:f.box,request_id:requestId})).p.error);
const eh=await pullJob(),ev=callback(eh);assert.deepEqual(ev.body.data,{box:f.box,request_id:requestId});
const p=await claimPublish(f,requestId);assert.equal(p.seq,1);const frame=await read(f,0,'Secure device test B',requestId);assert.equal(createHash('sha256').update(frame.raw).digest('hex'),p.digest);
const er=fixtureReceipt(eh,{});assert.equal((await send('/device/event/receipt',helperBody('receipt',er))).status,200);assert.equal((await send('/device/event/receipt',helperBody('receipt',er))).status,403);
assert.equal((await send('/device/request',body(f,'request',1))).status,403);await eventRpc('events/unsubscribe',{name:'dotdock.request_ready',arguments:{},delivery:{mode:'webhook',url:delivery.url}});
assert.equal(db.prepare('SELECT ciphertext FROM paired_event_subscription WHERE box=?').get(f.box).ciphertext,'');assert.equal(db.prepare('SELECT ciphertext FROM paired_event_job WHERE box=?').get(f.box).ciphertext,'');
console.log('PASS complete synthetic HTTP/MCP workflow: subscribe verified signed bytes, scoped helper proof/replay, device exact request, signed event, owner claim/publish, encrypted view, receipt/unsubscribe erasure. No actual provider model wake or physical microphone.');
// Device-derived callback helper credential: independent from account or
// provider signing keys. Source fixture only; a real device TLS test is pending.
const g=await pair();env.DD_PAIR_EVENT_BOX=g.box;env.DD_PAIR_EVENT_HELPER_MODE='paired_device_qa';delete env.DD_PAIR_EVENT_HELPER_KEY;env.DD_PAIR_EVENT_EXPIRES=String(Date.now()+110000);
const gKey=createHmac('sha256',g.keys.reader).update('dotdock/paired-event-helper/v1').digest();
function gProof(op,receipt,key=gKey){const ts=Date.now(),nonce=randomBytes(16).toString('hex'),tail=receipt?'\n'+createHash('sha256').update(JSON.stringify([receipt.raw,receipt.tag])).digest('hex'):'';return {box:g.box,ts,nonce,proof:createHmac('sha256',key).update('dd-paired-helper-v1\n'+op+'\n'+g.box+'\n'+ts+'\n'+nonce+tail).digest('hex'),...(receipt?{receipt}:{})};}
async function gPull(){for(let i=0;i<8;i++){const a=await send('/device/event/pull',gProof('pull'));assert.equal(a.status,200);const v=await a.json();if(v.state==='leased'){assert.equal(v.scope,scope);return v.job;}await new Promise(r=>setTimeout(r,20));}throw Error('No job');}
function gReceipt(job){const p=JSON.parse(job.raw);assert.equal(job.tag,createHmac('sha256',gKey).update('dd-paired-job-v1\0'+job.raw).digest('hex'));const v=JSON.parse(Buffer.from(p.bodyB64,'base64'));if(process.env.DD_NATIVE_JOB_FIXTURE){const n=spawnSync(process.env.DD_NATIVE_JOB_FIXTURE,[],{input:JSON.stringify(job)+'\n'+JSON.stringify({owner:p.owner,scope:p.scope,box:p.box,key:gKey.toString('hex'),now:Date.now()})+'\n',encoding:'utf8'});assert.equal(n.status,0,n.stderr);return JSON.parse(n.stdout);}
 const raw=JSON.stringify({version:1,owner:p.owner,scope:p.scope,box:p.box,id:p.id,nonce:p.nonce,expires:p.expires,status:200,contentType:'application/json',bodyB64:Buffer.from(JSON.stringify(v.challenge?{challenge:v.challenge}:{})).toString('base64')});return {raw,tag:createHmac('sha256',gKey).update('dd-paired-receipt-v1\0'+raw).digest('hex')};}
const gs=eventRpc('events/subscribe',{name:'dotdock.request_ready',arguments:{},delivery});assert.equal((await send('/device/event/pull',gProof('pull',null,helper))).status,403);const gj=await gPull();assert.equal((await send('/device/event/receipt',gProof('receipt',gReceipt(gj)))).status,200);assert((await gs).p.result.id);
const gr=await request(g,1),ge=await gPull();assert.deepEqual(JSON.parse(Buffer.from(JSON.parse(ge.raw).bodyB64,'base64')).data,{box:g.box,request_id:gr});await claimPublish(g,gr);await read(g,0,'Secure device test A',gr);
assert.equal((await send('/device/event/receipt',gProof('receipt',gReceipt(ge)))).status,200);await tool('revoke_synthetic_pairing',{pair_id:g.box});assert.equal((await send('/device/event/pull',gProof('pull'))).status,403);
console.log('PASS integrated device-derived helper transport: no fixed helper key, native-shaped receipt, exact paired event, revocation. Local synthetic provider echo only.');
