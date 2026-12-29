import assert from 'node:assert/strict';import {DatabaseSync} from 'node:sqlite';import {readFileSync,readdirSync} from 'node:fs';import {randomBytes,createHmac} from 'node:crypto';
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
assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);env.DD_WORK_CONSENT_DIGEST=rnd(32);env.DD_WORK_PROJECTS_JSON=JSON.stringify(["DotDock","ExampleProject"]);
assert.equal((await parse(await mcp('enable_protected_work_feed',{box}))).scope,'dotdock-project-work-only-v1');
const status={version:1,work:[{title:'DotDock fixture',detail:'Synthetic only',blocked:false}],reports:[],reminders:null,actions:null,usage:null};
assert((await parse(await mcp('publish_protected_device_work_status',{box,status}))).published);
const read=()=>{const ts=Date.now(),nonce=rnd(16);return {box,ts,nonce,proof:createHmac('sha256',keys.keys.reader).update('read\n'+box+'\n'+ts+'\n'+nonce).digest('hex')}};
const wire=await post('/durable/device/read',read());assert.equal(wire.status,200);assert(!((await wire.text()).includes('Synthetic')));
for(const route of ['/durable/device/mirror/poll','/durable/owner/publish-synthetic','/durable/owner/voice/offer','/durable/owner/frame','/durable/companion/private'])assert.equal((await post(route,{box},'owner')).status,403);
assert.equal((await app.fetch(new Request(origin+'/dock'),env)).status,403);
assert.equal((await app.fetch(new Request(origin+'/voice'),env)).status,403);
assert.equal((await app.fetch(new Request(origin+'/pair'),env)).status,200);
assert.equal((await app.fetch(new Request(origin+'/pair',{headers:{'oai-authenticated-user-id':subject,'oai-authenticated-user-email':env.DD_OWNER_EMAIL}}),env)).status,200);
env.DD_DASHBOARD_CONSENT_DIGEST=rnd(32);
assert((await parse(await mcp('enable_protected_dashboard_feed',{box}))).scope==='dotdock-dashboard-readonly-v1');
const extra={...status,reminders:[{title:'Synthetic reminder',when:'2026-12-30 09:00 PT',urgency:0}],actions:[{title:'Synthetic action task',detail:'Open',due:false}],usage:{label:'Work/Codex weekly',percent:77,reset_seconds:604800}};
assert((await parse(await mcp('publish_protected_dashboard_status',{box,status:extra}))).published);
const savedAttestation=env.DD_HARDWARE_ATTESTATION_DIGEST;env.DD_HARDWARE_ATTESTATION_DIGEST=rnd(32);assert.equal((await post('/durable/device/read',read())).status,403);env.DD_HARDWARE_ATTESTATION_DIGEST=savedAttestation;
// Real device unlink must revoke all owner-bound data/scopes atomically.
// Synthetic fixtures stand in for active voice and event records.
const rev=Number(active.revision),req=rnd(16),now=Date.now();
db.prepare("INSERT INTO durable_voice(request_id,box,owner,revision,scope,grant_id,recipient,worker_key_id,issued,expires,state,epk,iv,length,cipher) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)").run(req,box,owner,rev,'fixture-scope','fixture-grant','fixture-recipient','fixture-worker',now,now+10000,'claimed','x','x',1,'fixture-cipher');
db.prepare("INSERT INTO durable_voice_reply(request_id,box,owner,revision,expires,seq,wire,spoken_digest,audio_state,audio_iv,audio_cipher) VALUES(?,?,?,?,?,?,?,?,?,?,?)").run(req,box,owner,rev,now+10000,1,'fixture-wire','fixture-digest','ready','fixture-iv','fixture-cipher');
db.prepare("INSERT INTO durable_event_subscription(box,owner,revision,subscription_id,expires,state,wrapped) VALUES(?,?,?,?,?,?,?)").run(box,owner,rev,'fixture-sub',now+10000,'armed','fixture-wrapped');
db.prepare("INSERT INTO durable_event_outbox(request_id,box,owner,revision,event_id,expires,state) VALUES(?,?,?,?,?,?,?)").run(req,box,owner,rev,'fixture-event',now+10000,'queued');
const unlinkMac=(domain,id=box,key=keys.keys.reader,host=origin,who=owner)=>createHmac('sha256',key).update(domain+'\n'+host+'\n'+who+'\n'+id).digest('hex');
const unlinkProof=unlinkMac('dotdock/durable/unlink/request/v1'), receipt=unlinkMac('dotdock/durable/unlink/receipt/v1');
const unlink={box,proof:unlinkProof};
assert.equal((await post('/durable/device/unlink',{box,proof:'a'.repeat(64)})).status,403);
assert.equal((await post('/durable/device/unlink',{box:rnd(16),proof:unlinkProof})).status,403);
assert.equal((await post('/durable/device/unlink',{box,proof:unlinkMac('dotdock/durable/unlink/request/v1',box,keys.keys.reader,'https://wrong.chatgpt.site')})).status,403);
assert.equal((await post('/durable/device/unlink',unlink,'owner')).status,403);
assert.equal(db.prepare('SELECT phase FROM durable_link WHERE box=?').get(box).phase,'active');
assert.equal((await post('/durable/device/read',read())).status,200);
assert.deepEqual(await (await post('/durable/device/unlink',unlink)).json(),{unlinked:true,receipt});
// Lost response/reboot: the same old proof can obtain only the same receipt.
assert.deepEqual(await (await post('/durable/device/unlink',unlink)).json(),{unlinked:true,receipt});
assert.equal((await post('/durable/device/unlink',{box,proof:receipt})).status,403);
assert.equal((await post('/durable/device/read',read())).status,403);
assert.equal((await (await mcp('publish_protected_device_work_status',{box,status})).json()).error?.message,'denied');
const revoked=db.prepare('SELECT phase,sealed,public_response,publish_id FROM durable_link WHERE box=?').get(box);
assert.deepEqual({...revoked},{phase:'revoked',sealed:'',public_response:'',publish_id:''});
assert.equal(db.prepare('SELECT count(*) AS n FROM durable_nonce WHERE box=?').get(box).n,0);
assert.equal(db.prepare('SELECT count(*) AS n FROM protected_work_view WHERE box=?').get(box).n,0);
assert.equal(db.prepare('SELECT state FROM protected_work_grant WHERE box=?').get(box).state,'revoked');
assert.equal(db.prepare('SELECT state FROM protected_dashboard_grant WHERE box=?').get(box).state,'revoked');
assert.equal(db.prepare('SELECT count(*) AS n FROM protected_dashboard_view WHERE box=?').get(box).n,0);

assert.deepEqual({...db.prepare('SELECT state,cipher,epk,iv,length FROM durable_voice WHERE request_id=?').get(req)},{state:'revoked',cipher:'',epk:'',iv:'',length:0});
assert.deepEqual({...db.prepare('SELECT audio_state,wire,spoken_digest,audio_cipher,audio_iv FROM durable_voice_reply WHERE request_id=?').get(req)},{audio_state:'revoked',wire:'',spoken_digest:'',audio_cipher:'',audio_iv:''});
assert.deepEqual({...db.prepare('SELECT state,wrapped FROM durable_event_subscription WHERE box=?').get(box)},{state:'revoked',wrapped:''});
assert.equal(db.prepare('SELECT state FROM durable_event_outbox WHERE request_id=?').get(req).state,'revoked');
const tomb=db.prepare('SELECT proof_hash,receipt FROM durable_unlink_receipt WHERE box=?').get(box);
assert.notEqual(tomb.proof_hash,unlinkProof);assert.equal(tomb.receipt,receipt);
assert.equal((await parse(await mcp('list_linked_devices'))).devices.length,0);
// Relink generates fresh box and pairing keys and does not inherit old scope.
const d2=deviceOffer(),box2=d2.qr.pairId;
assert.notEqual(box2,box);
assert.equal((await post('/durable/owner/pair/begin',{offer:d2.qr},'other')).status,403);
const p2=await (await post('/durable/owner/pair/begin',{offer:d2.qr},'owner')).json(),keys2=derive(d2.privateKey,'device',d2.qr,p2.response);
assert.equal((await post('/durable/owner/pair/confirm',{box:box2,code:p2.code},'owner')).status,200);
assert.equal((await (await post('/durable/device/pair/confirm',{pair_id:box2,proof:await deviceConfirmationProof(keys2.keys.reader.toString('hex'),box2,keys2.transcriptHash,keys2.sas)})).json()).phase,'active');
assert.equal((await mcp('enable_protected_work_feed',{box:box2})).status,403);
assert.equal((await post('/durable/device/unlink',{box:box2,proof:unlinkProof})).status,403);
// Owner-side revoke also creates the exact receipt needed by a device later.
assert.equal((await post('/durable/owner/revoke',{box:box2},'owner')).status,200);
const proof2=unlinkMac('dotdock/durable/unlink/request/v1',box2,keys2.keys.reader);
const receipt2=unlinkMac('dotdock/durable/unlink/receipt/v1',box2,keys2.keys.reader);
assert.deepEqual(await (await post('/durable/device/unlink',{box:box2,proof:proof2})).json(),{unlinked:true,receipt:receipt2});
console.log('PASS full isolated gateway entry: earlier tests, authenticated unlink, idempotent lost-response retry, old grant/data/voice/event revoke, new link without inherited scope, owner revoke receipt, other-account deny. No live user data.');
