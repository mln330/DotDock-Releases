// LOCAL TEST FIXTURE ONLY. Never deploy, never accept real identities or callback credentials.
// Run the exact generated regular-lab Worker with real SQLite; simulated platform callback and Dot response.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import {createServer} from 'node:http';
import {DatabaseSync} from 'node:sqlite';
import {createHmac} from 'node:crypto';
import {EventEmitter} from 'node:events';
import {makeRegistry} from './node-events-registry.mjs';
import {makeTransport,EVENT} from './node-callback-offline.mjs';
import worker,{ownerHash} from '../../browser/dist/server/index.js';
const origin='https://fixture.invalid',scope='f'.repeat(32),owner='fixture-owner',hash=await ownerHash(scope,owner);
const start=Date.now(),end=start+119000;
const db=new DatabaseSync(':memory:');db.exec(fs.readFileSync(new URL('../../browser/drizzle/0003_generic_requests.sql',import.meta.url),'utf8'));
const DB={prepare(sql){const st=db.prepare(sql);return{bind(...params){return{first:async()=>st.get(...params)??null,run:async()=>({meta:{changes:Number(st.run(...params).changes)}}),execute:()=>sql.trim().startsWith('SELECT')?{results:st.all(...params),meta:{changes:0}}:{results:[],meta:{changes:Number(st.run(...params).changes)}}}}}},batch:async arr=>{db.exec('BEGIN');try{const rows=arr.map(x=>x.execute());db.exec('COMMIT');return rows;}catch(e){db.exec('ROLLBACK');throw e}}};
const env={DB,GENERIC_MODE:'commission',GENERIC_SCOPE:scope,GENERIC_OWNER_HASH:hash,GENERIC_ORIGIN:origin,PRIVATE_OWNER_GATE_ATTESTED:'true',GENERIC_SUPERVISED_ATTESTED:'true',GENERIC_START_MS:String(start),GENERIC_EXPIRES_MS:String(end)};
const eventsDb=new DatabaseSync(':memory:'),ctx={},host='callback.example.invalid',url='https://'+host+'/event',secret='whsec_'+Buffer.alloc(32,4).toString('base64'),hosts=new Set([host]);
const registry=makeRegistry({db:eventsDb,key:Buffer.alloc(32,3),ownerHash:hash,scope,allowedHosts:hosts,authorizeOwner:c=>c===ctx,authorizeRequest(c,{ownerHash,scope:sc,requestId}){
 if(c!==ctx||ownerHash!==hash||sc!==scope)return null;
 const r=db.prepare("SELECT r.request_id,r.state,r.expires_ms,s.revoked,s.expires_ms AS session_expires FROM generic_requests r JOIN generic_sessions s ON s.scope=r.scope AND s.owner_hash=r.owner_hash WHERE r.scope=? AND r.owner_hash=? AND r.request_id=?").get(scope,hash,requestId);
 return r&&!r.revoked&&r.session_expires>Date.now()?{id:r.request_id,pending:r.state==='pending',ownerSubmitted:true,expires:Math.min(r.expires_ms,r.session_expires)}:null;
}});
let delivered=[],claims=[],metrics=[],errors=[];
const send=makeTransport({allowedHosts:hosts,resolve:async h=>{assert.equal(h,host);return[{address:'8.8.8.8',family:4}]},request:(opts,cb)=>{
 assert.equal(opts.hostname,host);assert.equal(opts.servername,host);assert.equal(opts.rejectUnauthorized,true);
 opts.lookup(host,{all:false},(e,ip)=>{assert.ifError(e);assert.equal(ip,'8.8.8.8')});
 const x=new EventEmitter();x.destroy=()=>{};
 x.end=body=>{const h=opts.headers;assert.equal(h['webhook-signature'],'v1,'+createHmac('sha256',Buffer.from(secret.slice(6),'base64')).update(h['webhook-id']+'.'+h['webhook-timestamp']+'.').update(body).digest('base64'));const event=JSON.parse(body);
 queueMicrotask(()=>{const res=new EventEmitter();res.destroy=()=>{};res.statusCode=200;res.headers={'content-type':'application/json'};cb(res);
 if(event.type!=='verification'){assert.deepEqual(Object.keys(event.data),['request_id']);delivered.push({...event,at:Date.now()});}
 res.emit('data',Buffer.from(JSON.stringify(event.type==='verification'?{challenge:event.challenge}:{received:true})));res.emit('end');});};return x;
}});
await registry.subscribe(ctx,{name:EVENT,arguments:{},delivery:{mode:'webhook',url,secret},cursor:null,ttlMs:119000},send);
const rpc=async(name,args={})=>worker.fetch(new Request(origin+'/mcp',{method:'POST',headers:{'Content-Type':'application/json','oai-authenticated-user-id':owner},body:JSON.stringify({jsonrpc:'2.0',id:1,method:'tools/call',params:{name,arguments:args}})}),env);
async function dispatch(id){
 try{
  registry.enqueue(ctx,id);const result=await registry.dispatch(ctx,send);assert.equal(result.status,200);
  const event=delivered.at(-1);assert.equal(event.data.request_id,id);
  const responses=await Promise.all([rpc('claim_pending_generic',{request_id:id}),rpc('claim_pending_generic',{request_id:id})]);
  const matched=(await Promise.all(responses.map(x=>x.json()))).flatMap(r=>r.result?.structuredContent?.requests??[]);
  assert.equal(matched.length,1);const c=matched[0];assert.equal(c.request_id,id);assert.equal(c.source,'native_voice');
  claims.push({id,at:Date.now(),text:c.transcript});
  assert.equal(db.prepare('SELECT transcript FROM generic_requests WHERE request_id=?').get(id).transcript,null);
  // Fixture response generator samples distinct composable ViewSpecs, not a model or magic phrase parser.
  const n=claims.length,view={version:2,view_id:'browser-fixture-'+n,title:'Fixture view '+n,nodes:n%2?
    [{type:'chart',style:'line',label:'Synthetic series',min:-10,max:40,points:[{label:'One',value:-3},{label:'Two',value:13},{label:'Three',value:37}]}]:
    [{type:'hero',icon:'queue',label:'Synthetic overview',value:'12',detail:'Fixture data only'},{type:'grid',columns:2,children:[{type:'metric',label:'First',value:7},{type:'metric',label:'Second',value:5}]}]};
  const pub=await(await rpc('publish_generic_view',{request_id:id,claim_id:c.claim_id,view})).json();assert.equal(pub.result.structuredContent.state,'ready');
 }catch(e){errors.push(e.message);}
}
const server=createServer(async(req,res)=>{
 try{
  if(req.url==='/__fixture/metrics'){
   const rows=db.prepare('SELECT request_id,state,transcript,view,source FROM generic_requests ORDER BY seq').all();
   res.writeHead(200,{'content-type':'application/json'});res.end(JSON.stringify({rows,delivered:delivered.map(x=>({id:x.data.request_id,at:x.at})),claims,metrics,errors}));return;
  }
  const chunks=[];let bytes=0;for await(const b of req){bytes+=b.length;if(bytes>8192)throw Error('oversize');chunks.push(b)}
  const hs=new Headers();for(const [k,v] of Object.entries(req.headers))if(typeof v==='string'&&!['host','connection','content-length','oai-authenticated-user-id'].includes(k))hs.set(k,v);
  hs.set('oai-authenticated-user-id',owner); // Test-only identity adapter, never deployed.
  const route=new URL(req.url,origin);assert.equal(route.origin,origin);
  const result=await worker.fetch(new Request(route,{method:req.method,headers:hs,...(['GET','HEAD'].includes(req.method)?{}:{body:Buffer.concat(chunks)})}),env);
  const body=Buffer.from(await result.arrayBuffer());
  res.writeHead(result.status,Object.fromEntries(result.headers));res.end(body);
  if(route.pathname==='/api/requests'&&result.status===202){const id=JSON.parse(body).request_id;metrics.push({id,submitted:Date.now()});void dispatch(id);}
  if(route.pathname==='/api/request-ack'&&result.status===200){const id=JSON.parse(body).request_id;const row=metrics.find(x=>x.id===id);if(row)row.ack=Date.now();}
 }catch(e){errors.push(e.message);res.writeHead(500);res.end('fixture failed')}
});
server.listen(0,'127.0.0.1',()=>console.log(JSON.stringify({port:server.address().port})));
const stop=()=>{server.close();registry.close();eventsDb.close();db.close();};process.on('SIGTERM',stop);
