import assert from 'node:assert/strict';
import {labFetch,ownerHash} from '/tmp/dotdock-combined-worker.mjs';
const base=process.env.DOTDOCK_TEST_ORIGIN ?? 'http://localhost:8787';const owner='synthetic-owner';
const scope='a'.repeat(32); const hash=await ownerHash(scope,owner);const end=Date.now()+90000;let writes=0;
const DB={prepare(sql){return {bind(){return this},async first(){assert.ok(sql.startsWith('SELECT '));return null},async run(){writes++;throw Error('unexpected write')}}}};
const env={GENERIC_MODE:'commission',GENERIC_SCOPE:scope,GENERIC_OWNER_HASH:hash,GENERIC_ORIGIN:base,GENERIC_START_MS:String(Date.now()-1000),GENERIC_EXPIRES_MS:String(end),GENERIC_SUPERVISED_ATTESTED:'true',PRIVATE_OWNER_GATE_ATTESTED:'true',DB};
const get=(p,e=env,user=owner,headers={})=>labFetch(new Request(base+p,{headers:{...(user?{'oai-authenticated-user-id':user}:{}),...headers}}),e);
const root=await get('/?v=11',env,owner,{'sec-fetch-site':'cross-site','sec-fetch-mode':'navigate','sec-fetch-dest':'document'}); assert.equal(root.status,200);let h=await root.text();assert.ok(h.includes(`data-live-end="${end}"`));assert.ok(h.includes('lab-main.mjs'));assert.ok(h.includes('Usage glance')&&h.includes('view-cfp'));
const off=await get('/?v=11',{GENERIC_MODE:'off'});assert.equal(off.status,200);assert.ok((await off.text()).includes('data-live-end="0"'));
assert.equal((await get('/?v=11',env,'wrong')).status,401);assert.equal((await get('/',env,'')).status,401);
assert.equal((await get('/',env,owner,{'sec-fetch-site':'cross-site','sec-fetch-mode':'no-cors','sec-fetch-dest':'iframe'})).status,403);
for(const p of ['/lab-main.mjs','/lab-transport.mjs','/native-ptt-main.mjs','/dotdock-renderer-v14.mjs','/dotdock-renderer-v14.wasm','/renderer.html','/protocol.html','/unpaired/','/mic-rehearsal.html']){let r=await get(p,env);assert.equal(r.status,200,p);assert.ok((await r.arrayBuffer()).byteLength>100,p);if(['renderer.html','protocol.html','unpaired/'].some(x=>p.endsWith(x)))assert.ok(r.headers.get('content-security-policy').includes('sha256-'),p);}
assert.equal((await get('/api/request-state',{GENERIC_MODE:'off'})).status,410);assert.equal((await get('/api/request-state',env,'wrong')).status,401);assert.equal((await get('/nonexistent')).status,404);assert.equal(writes,0);console.log('PASS unified root live/off/owner/cross-site, nine preserved asset routes, API isolation, no writes');
