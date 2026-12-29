// Test the private catalog staging gate independently of the actual event TTL.
import assert from 'node:assert/strict';import {createHash,randomBytes} from 'node:crypto';
const {default:worker}=await import(process.env.DD_BUNDLED_WORKER||'./worker.mjs');
const origin='https://fixture.chatgpt.site',scope='a'.repeat(32),owner='synthetic-owner';
const env={DD_MODE:'synthetic',DD_SCOPE:scope,DD_ORIGIN:origin,DD_EXPIRES:String(Date.now()+600000),DD_OWNER_HASH:createHash('sha256').update('dotdock/single-site/owner/v1:'+scope+':'+owner).digest('hex'),DD_PAIR_MODE:'synthetic',DD_PAIR_WRAP:randomBytes(32).toString('hex'),DB:{prepare(){throw Error('catalog must not access data')}}};
const rpc=async(method,params={},who=owner)=>{const r=await worker.fetch(new Request(origin+'/mcp',{method:'POST',headers:{'Content-Type':'application/json',...(who?{'oai-authenticated-user-id':who}:{})},body:JSON.stringify({jsonrpc:'2.0',id:1,method,params})}),env);return {status:r.status,json:await r.json()};};
assert.deepEqual((await rpc('server/discover')).json.result.capabilities,{tools:{}});assert.equal((await rpc('events/list')).json.error.code,-32602);
env.DD_PAIR_EVENT_CATALOG_ONLY='synthetic_discovery';
assert.deepEqual((await rpc('server/discover')).json.result.capabilities,{tools:{},events:{}});
assert.equal((await rpc('events/list')).json.result.events[0].name,'dotdock.request_ready');
assert.equal((await rpc('events/list',{},'different')).status,401);assert.equal((await rpc('events/list',{},null)).status,401);
assert.equal((await rpc('events/subscribe',{name:'dotdock.request_ready',arguments:{},delivery:{mode:'webhook',url:'https://connectors.api.openai.com/qa',secret:'synthetic'}})).json.error.code,-32602);
assert.equal((await rpc('events/unsubscribe')).json.error.code,-32602);
for(const path of ['/device/event/pull','/device/event/receipt']){const r=await worker.fetch(new Request(origin+path,{method:'POST',headers:{'Content-Type':'application/json'},body:'{}'}),env);assert.equal(r.status,403);}
env.DD_EXPIRES=String(Date.now()-1);assert.equal((await rpc('events/list')).status,410);
console.log('PASS owner-only discovery catalog staging; no DB access, no subscription or callback until short live window.');
