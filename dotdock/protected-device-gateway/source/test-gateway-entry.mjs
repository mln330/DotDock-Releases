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
assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);env.DD_WORK_CONSENT_DIGEST=rnd(32);assert.equal((await mcp('enable_protected_work_feed',{box})).status,403);env.DD_WORK_PROJECTS_JSON=JSON.stringify(["DotDock","ExampleProject"]);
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
const readDashboard=()=>{const ts=Date.now(),nonce=rnd(16);return {box,ts,nonce,proof:createHmac('sha256',keys.keys.reader).update('read-dashboard\n'+box+'\n'+ts+'\n'+nonce).digest('hex')}};
const extra={...status,reminders:[{title:'Synthetic reminder',when:'2026-12-30 09:00 PT',urgency:0}],actions:[{title:'Synthetic action task',detail:'Open',due:false}],usage:{label:'Work/Codex weekly',percent:77,reset_seconds:604800}};
const tools=async()=>((await (await post('/mcp',{jsonrpc:'2.0',id:2,method:'tools/list'},'owner')).json()).result.tools.map(x=>x.name));
assert(!(await tools()).includes('publish_protected_dashboard_status'));
assert.equal((await mcp('enable_protected_dashboard_feed',{box})).status,403);
assert.equal((await post('/durable/device/dashboard/read',readDashboard())).status,403);
env.DD_DASHBOARD_CONSENT_DIGEST=env.DD_WORK_CONSENT_DIGEST;
assert.equal((await mcp('enable_protected_dashboard_feed',{box})).status,403);
env.DD_DASHBOARD_CONSENT_DIGEST=rnd(32);
assert((await tools()).includes('publish_protected_dashboard_status'));
assert.equal((await mcp('enable_protected_dashboard_feed',{box},'other')).status,403);
assert.equal((await parse(await mcp('enable_protected_dashboard_feed',{box}))).scope,'dotdock-dashboard-readonly-v1');

// Actual native HTTP endpoint negotiation with flag-off worker: v2 is a
// distinct signed domain and old route remains unchanged.
const vpub=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},true,['deriveBits']);
env.DD_WORKER_ID=rnd(16);env.DD_WORKER_KEY=rnd(32);env.DD_WORKER_RECIPIENT=Buffer.from(await crypto.subtle.exportKey('raw',vpub.publicKey)).toString('hex');env.DD_EVENT_WRAP=rnd(32);
db.prepare("INSERT INTO durable_event_subscription(box,owner,revision,subscription_id,expires,state,wrapped) VALUES(?,?,?,?,?,'armed','fixture-only')").run(box,owner,active.revision,'fixture',Date.now()+600000);
function intent(version,route,ts=Date.now()){const nonce=rnd(16),proof=createHmac('sha256',keys.keys.reader).update(['dotdock/durable/voice/intent/'+version,origin,owner,box,ts,nonce].join('\n')).digest('hex');return post('/durable/device/voice/'+route,{box,ts,nonce,proof})}
async function cancelVoice(x){const ts=Date.now(),nonce=rnd(16),proof=createHmac('sha256',keys.keys.reader).update(['dotdock/native-audio/cancel/v1',origin,owner,box,x.request_id,x.expires,ts,nonce].join('\n')).digest('hex');const p=await post('/durable/device/voice/audio-cancel',{box,request_id:x.request_id,ts,nonce,proof});assert.equal(p.status,200);assert.deepEqual(await p.json(),{cancelled:true})}
assert.equal((await intent('v1','request-intent-v2')).status,403);
let long=await intent('v2','request-intent-v2');assert.equal(long.status,202);long=await long.json();
assert.equal(db.prepare('SELECT expires-issued AS ttl FROM durable_voice WHERE request_id=?').get(long.request_id).ttl,300000);
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM durable_event_outbox WHERE request_id=?').get(long.request_id).n,0);
assert.equal((await intent('v2','request-intent-v2')).status,403);await cancelVoice(long);
let old=await intent('v1','request-intent');assert.equal(old.status,202);old=await old.json();
assert.equal(db.prepare('SELECT expires-issued AS ttl FROM durable_voice WHERE request_id=?').get(old.request_id).ttl,120000);await cancelVoice(old);

assert((await parse(await mcp('publish_protected_dashboard_status',{box,status:extra}))).published);
const dw=await post('/durable/device/dashboard/read',readDashboard());assert.equal(dw.status,200);assert(!(await dw.text()).includes('Synthetic'));
assert.equal((await post('/durable/device/dashboard/read',read())).status,403);
assert.equal((await post('/durable/device/read',readDashboard())).status,403);
assert.equal((await post('/durable/device/dashboard/read',readDashboard(),'none','https://different.chatgpt.site')).status,403);
env.DD_DASHBOARD_CONSENT_DIGEST='';
assert.equal((await post('/durable/device/dashboard/read',readDashboard())).status,403);
assert.equal((await post('/durable/device/read',read())).status,200);
assert((await parse(await mcp('revoke_protected_dashboard_feed',{box}))).revoked);
assert.equal(db.prepare('SELECT COUNT(*) AS n FROM protected_dashboard_view').get().n,0);
env.DD_HARDWARE_ATTESTATION_DIGEST=rnd(32);assert.equal((await post('/durable/device/read',read())).status,403);
assert((await parse(await mcp('revoke_protected_work_feed',{box}))).revoked);assert.equal((await post('/durable/device/read',read())).status,403);
console.log('PASS full isolated gateway entry: locked/bootstrap/active, pairing, separate consent and hardware gates, encrypted native status, no browser dashboard/mirror/phone audio or synthetic routes, revoke cleanup. Platform identity simulated, no live user data.');

for(const [flag,expected] of [[undefined,false],['off',false],['on',true],['invalid',false]]){
 if(flag===undefined)delete env.DD_SPOKEN_ANSWERS;else env.DD_SPOKEN_ANSWERS=flag;
 assert.equal((await parse(await mcp('get_device_link_status'))).spoken_answers_enabled,expected);
}
console.log('PASS actual gateway defaults spoken output OFF; explicit on only');
// Default mode is the existing worker, never paid API. Invalid explicit API
// configuration fails closed; only a separately scoped host config exposes
// transcription. Unknown event, wrong owner, and external worker routes deny
// before provider invocation.
const testWorkerKeyPair=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},true,['deriveBits']);
env.DD_WORKER_ID=rnd(16);env.DD_WORKER_KEY=rnd(32);env.DD_WORKER_RECIPIENT=Buffer.from(await crypto.subtle.exportKey('raw',testWorkerKeyPair.publicKey)).toString('hex');env.DD_EVENT_WRAP=rnd(32);
let paidCalls=0;const savedFetch=globalThis.fetch;globalThis.fetch=async()=>{paidCalls++;throw Error('mock should not be invoked')};
try{
 assert.equal((await parse(await mcp('get_device_link_status'))).speech_provider,'worker');assert(!(await tools()).includes('claim_paired_voice_transcript'));
 env.DD_SPEECH_PROVIDER='openai';
 assert.equal((await parse(await mcp('get_device_link_status'))).speech_provider,'disabled');assert(!(await tools()).includes('publish_paired_voice_reply'));
 const sitePair=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},true,['deriveBits']);
 Object.assign(env,{DD_SITE_AUDIO_ID:rnd(16),DD_SITE_AUDIO_KEY:rnd(32),DD_SITE_AUDIO_RECIPIENT:Buffer.from(await crypto.subtle.exportKey('raw',sitePair.publicKey)).toString('hex'),DD_SITE_AUDIO_PRIVATE_JWK:JSON.stringify(await crypto.subtle.exportKey('jwk',sitePair.privateKey)),DD_OPENAI_SPEECH_CONSENT_DIGEST:rnd(32),DD_OPENAI_DAILY_CALL_LIMIT:'2',OPENAI_API_KEY:'synthetic-placeholder-not-live-key'});
 assert.equal((await parse(await mcp('get_device_link_status'))).speech_provider,'openai');assert((await tools()).includes('claim_paired_voice_transcript'));
 const args={box,request_id:rnd(16),public_only:true};
 assert.equal((await mcp('claim_paired_voice_transcript',args,'other')).status,403);
 assert.equal((await mcp('claim_paired_voice_transcript',args)).status,403);
 assert.equal((await post('/durable/worker/claim',{request_id:args.request_id,ts:Date.now(),nonce:rnd(16),proof:rnd(32)})).status,403);
 env.DD_OPENAI_SPEECH_CONSENT_DIGEST=env.DD_WORK_CONSENT_DIGEST;
 assert.equal((await parse(await mcp('get_device_link_status'))).speech_provider,'disabled');
 env.DD_SPEECH_PROVIDER='worker';assert.equal((await parse(await mcp('get_device_link_status'))).speech_provider,'worker');assert.equal(paidCalls,0);
 console.log('PASS actual gateway default/explicit provider switch, missing/duplicate consent deny, exact owner/event and external provider routes blocked, no API invocation')
}finally{globalThis.fetch=savedFetch}
