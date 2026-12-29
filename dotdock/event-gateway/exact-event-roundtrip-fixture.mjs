// Integration fixture across the actual request Worker, encrypted registry and compiled LVGL.
// Synthetic owner/transport only. Never delivers a real callback or contacts a model.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {DatabaseSync} from 'node:sqlite';
import {createHmac} from 'node:crypto';
import {EventEmitter} from 'node:events';
import {makeWorker,ownerHash} from '../../browser/unified-lab/generic-worker.mjs';
import {makeRegistry} from './node-events-registry.mjs';
import {makeTransport,EVENT} from './node-callback-offline.mjs';
import load from '../../browser/dist/dotdock-renderer-v23.mjs';
const db=new DatabaseSync(':memory:');db.exec(fs.readFileSync(new URL('../../browser/drizzle/0003_generic_requests.sql',import.meta.url),'utf8'));
const DB={prepare(s){const st=db.prepare(s);return{bind(...p){return{first:async()=>st.get(...p)||null,run:async()=>({meta:{changes:Number(st.run(...p).changes)}}),execute:()=>s.trim().startsWith('SELECT')?{results:st.all(...p),meta:{changes:0}}:{results:[],meta:{changes:Number(st.run(...p).changes)}}}}}},batch:async a=>{db.exec('BEGIN');try{const out=a.map(x=>x.execute());db.exec('COMMIT');return out}catch(e){db.exec('ROLLBACK');throw e}}};
let now=1780000000000,networkCalls=0;globalThis.fetch=async()=>{networkCalls++;throw Error('no internet')};
const scope='a'.repeat(32),owner='synthetic-owner',hash=await ownerHash(scope,owner),origin='https://fixture.invalid',w=makeWorker(()=>now);
const env={DB,GENERIC_MODE:'commission',GENERIC_SCOPE:scope,GENERIC_OWNER_HASH:hash,GENERIC_ORIGIN:origin,PRIVATE_OWNER_GATE_ATTESTED:'true',GENERIC_SUPERVISED_ATTESTED:'true',GENERIC_START_MS:String(now),GENERIC_EXPIRES_MS:String(now+120000)};
const browserHeaders={'Origin':origin,'Sec-Fetch-Site':'same-origin','X-DotDock-Request':'generic-v1'};
const post=(path,body,browser=true,principal=owner)=>w.fetch(new Request(origin+path,{method:'POST',headers:{'Content-Type':'application/json','oai-authenticated-user-id':principal,...(browser?browserHeaders:{})},body:JSON.stringify(body)}),env);
const call=async(name,args={},principal=owner)=>(await post('/mcp',{jsonrpc:'2.0',id:1,method:'tools/call',params:{name,arguments:args}},false,principal)).json();
async function submit(id,text){const n=await (await post('/api/request-nonce',{})).json();const r=await post('/api/requests',{nonce:n.nonce,submission_id:id.repeat(32),transcript:text,source:'native_voice',consent:true});assert.equal(r.status,202);return(await r.json()).request_id;}
async function cancel(id){const n=await (await post('/api/request-nonce',{purpose:'cancel',request_id:id})).json();assert.equal((await post('/api/request-cancel',{request_id:id,nonce:n.nonce})).status,200);}
const eventDb=new DatabaseSync(':memory:'),ctx={authorized:true},key=Buffer.alloc(32,19),host='callback.example.invalid',url='https://'+host+'/event',secret='whsec_'+Buffer.alloc(32,7).toString('base64'),hosts=new Set([host]);
const registry=makeRegistry({db:eventDb,key,ownerHash:hash,scope,allowedHosts:hosts,authorizeOwner:c=>c===ctx,authorizeRequest:(c,{ownerHash,scope:sc,requestId})=>{
 if(c!==ctx||ownerHash!==hash||sc!==scope)return null;
 const r=db.prepare("SELECT r.request_id,r.state,r.expires_ms,s.revoked,s.expires_ms AS session_expires FROM generic_requests r JOIN generic_sessions s ON s.scope=r.scope AND s.owner_hash=r.owner_hash WHERE r.scope=? AND r.owner_hash=? AND r.request_id=?").get(scope,hash,requestId);
 if(!r||r.revoked!==0||r.session_expires<=now)return null;
 return{id:r.request_id,pending:r.state==='pending',ownerSubmitted:true,expires:Math.min(r.expires_ms,r.session_expires)};
},clock:()=>now});
const received=[];let mockConnections=0;
const send=makeTransport({allowedHosts:hosts,clock:()=>now,resolve:async h=>{assert.equal(h,host);return[{address:'8.8.8.8',family:4}]},request:(opts,cb)=>{
 assert.equal(opts.hostname,host);assert.equal(opts.servername,host);assert.equal(opts.rejectUnauthorized,true);
 opts.lookup(host,{all:false},(e,ip)=>{assert.ifError(e);assert.equal(ip,'8.8.8.8')});
 mockConnections++;const x=new EventEmitter();x.destroy=()=>{};
 x.end=body=>{const h=opts.headers;assert.equal(h['webhook-signature'],'v1,'+createHmac('sha256',Buffer.from(secret.slice(6),'base64')).update(h['webhook-id']+'.'+h['webhook-timestamp']+'.').update(body).digest('base64'));const event=JSON.parse(body);
 queueMicrotask(()=>{const response=new EventEmitter();response.destroy=()=>{};response.statusCode=200;response.headers={'content-type':'application/json'};cb(response);
 if(event.type!=='verification'){assert.deepEqual(Object.keys(event.data),['request_id']);assert.ok(!JSON.stringify(event).includes('fictional'));received.push(event);}
 response.emit('data',Buffer.from(JSON.stringify(event.type==='verification'?{challenge:event.challenge}:{received:true})));response.emit('end');});};return x
}});
await registry.subscribe(ctx,{name:EVENT,arguments:{},delivery:{mode:'webhook',url,secret},cursor:null,ttlMs:120000},send);
assert.equal(mockConnections,1);assert.equal((await registry.dispatch(ctx,send)).state,'empty');
const obsolete=await submit('1','Show a fictional prior task');registry.enqueue(ctx,obsolete);await registry.dispatch(ctx,send);assert.equal(received.length,1);await cancel(obsolete);
const current=await submit('2','Show a fictional workshop chart');registry.enqueue(ctx,current);registry.enqueue(ctx,current);
const logical=(x)=>x.result.structuredContent.requests;
assert.deepEqual(logical(await call('claim_pending_generic',{request_id:obsolete})),[]);
assert.deepEqual(logical(await call('claim_pending_generic',{request_id:'f'.repeat(32)})),[]);
assert.ok((await call('claim_pending_generic',{request_id:'invalid'})).error);
assert.equal(db.prepare('SELECT state FROM generic_requests WHERE request_id=?').get(current).state,'pending');
await registry.dispatch(ctx,send);assert.equal(received.length,2);assert.equal(received[1].data.request_id,current);
assert.equal((await registry.dispatch(ctx,send)).state,'empty');assert.deepEqual(logical(await call('claim_pending_generic',{request_id:obsolete})),[]);
const claims=(await Promise.all([call('claim_pending_generic',{request_id:current}),call('claim_pending_generic',{request_id:current})])).flatMap(x=>x.result?.structuredContent?.requests??[]);
assert.equal(claims.length,1);assert.equal(claims[0].request_id,current);assert.equal(claims[0].transcript,'Show a fictional workshop chart');
assert.equal(db.prepare('SELECT transcript FROM generic_requests WHERE request_id=?').get(current).transcript,null);
const view={version:2,view_id:'fixture-signed-chart',title:'Synthetic print times',nodes:[{type:'chart',style:'line',label:'Minutes',points:[{label:'A',value:42},{label:'B',value:64},{label:'C',value:29}],min:0,max:100}]};
assert.ok((await call('publish_generic_view',{request_id:obsolete,claim_id:claims[0].claim_id,view})).error);
assert.equal((await call('publish_generic_view',{request_id:current,claim_id:claims[0].claim_id,view})).result.structuredContent.state,'ready');
const state=await (await w.fetch(new Request(origin+'/api/request-state/'+current,{headers:{'oai-authenticated-user-id':owner}}),env)).json();assert.deepEqual(state.view,view);
globalThis.ImageData=class{constructor(data){this.data=data}};const render=await load({instantiateWasm(imports,receive){const module=new WebAssembly.Module(fs.readFileSync(new URL('../../browser/dist/dotdock-renderer-v23.wasm',import.meta.url)));const instance=new WebAssembly.Instance(module,imports);receive(instance,module);return instance.exports;},canvas:{getContext(){return{putImageData(){}}}}});render.ccall('dd_render_init','number',[],[]);assert.equal(render.ccall('dd_render_view','number',['string'],[JSON.stringify(state.view)]),1);
const ackNonce=await(await post('/api/request-nonce',{purpose:'ack',request_id:current})).json();assert.equal((await post('/api/request-ack',{request_id:current,nonce:ackNonce.nonce})).status,200);
assert.equal(db.prepare('SELECT view FROM generic_requests WHERE request_id=?').get(current).view,null);
assert.deepEqual(logical(await call('claim_pending_generic',{request_id:current})),[]);
const noWake=await submit('3','Show a fictional cancelled item');registry.enqueue(ctx,noWake);await cancel(noWake);const oldCount=mockConnections;await registry.dispatch(ctx,send);assert.equal(mockConnections,oldCount);
const manual=await submit('4','Show a fictional manual test');assert.equal(logical(await call('claim_pending_generic'))[0].request_id,manual);
assert.equal(networkCalls,0);registry.close();eventDb.close();db.close();console.log('PASS actual request SQLite -> signed mock event -> exact claim, wrong/stale/duplicate and cancelled denied, native LVGL line chart -> exact ACK. Manual claim compatibility. Zero real network/model calls.');
