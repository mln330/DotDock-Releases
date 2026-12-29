import assert from 'node:assert/strict';
import fs from 'node:fs';
import {DatabaseSync} from 'node:sqlite';
import {createHmac,randomBytes} from 'node:crypto';
import {makeTrustedSender,pollTrustedHelper} from '../../dotdock/event-gateway/trusted-commissioning-sender.mjs';
import {makeLiveTransport} from './live-transport.mjs';
const code=fs.readFileSync(new URL('../dist/server/index.js',import.meta.url),'utf8');
const {labFetch,ownerHash,default:worker}=await import('data:text/javascript;base64,'+Buffer.from(code).toString('base64'));
const origin='https://private.example.test',principal='fixture-owner',scope='a'.repeat(32),owner=await ownerHash(scope,principal),key=Buffer.alloc(32,7),secret=Buffer.alloc(32,8),host='connectors.api.openai.com';
const delivery={mode:'webhook',url:'https://'+host+'/opaque-fixture',secret:'whsec_'+secret.toString('base64')};
const params={name:'dotdock.request_ready',arguments:{},delivery,cursor:null};
const rand=()=>randomBytes(16).toString('hex');
function setup({activation=true,wrongEcho=false,holdEvent=false,holdCheck=false,qa=false}={}){
 const sql=new DatabaseSync(':memory:');for(const n of ['0003_generic_requests','0006_commission_jobs','0007_commission_diagnostics','0008_activation','0009_activation_qa'])sql.exec(fs.readFileSync(new URL('../drizzle/'+n+'.sql',import.meta.url),'utf8'));
 const DB={prepare(q){return {bind(...args){const stmt=sql.prepare(q);return {q,args,async first(){return stmt.get(...args)},async run(){return {meta:{changes:Number(stmt.run(...args).changes)}}}}}}},async batch(a){sql.exec('BEGIN IMMEDIATE');try{const out=a.map(v=>/^SELECT/.test(v.q)?{results:sql.prepare(v.q).all(...v.args)}:{meta:{changes:Number(sql.prepare(v.q).run(...v.args).changes)}});sql.exec('COMMIT');return out}catch(e){sql.exec('ROLLBACK');throw e}}};
 const start=Date.now()-100,end=start+120000,id=rand();
 const env={DB,PRIVATE_OWNER_GATE_ATTESTED:'true',STATUS_MODE:'enabled',STATUS_SCOPE:scope,STATUS_OWNER_HASH:owner,STATUS_ORIGIN:origin,STATUS_ENCRYPTION_KEY:'b'.repeat(64),GENERIC_MODE:'commission',GENERIC_SCOPE:scope,GENERIC_OWNER_HASH:owner,GENERIC_ORIGIN:origin,GENERIC_SUPERVISED_ATTESTED:'true',GENERIC_START_MS:String(start),GENERIC_EXPIRES_MS:String(end),EVENT_DISCOVERY_PROBE:'true',DD_COMMISSION_MODE:'enabled',DD_COMMISSION_VERIFY_ONLY:'enabled',DD_COMMISSION_SERVICE_ACCESS:'enabled',DD_COMMISSION_ID:id,DD_COMMISSION_SCOPE:scope,DD_COMMISSION_OWNER_HASH:owner,DD_COMMISSION_KEY_HEX:key.toString('hex'),DD_COMMISSION_EXPIRES_MS:String(end),DD_COMMISSION_CALLBACK_HOST:host,DD_ACTIVATION_MODE:activation?'one_request':'off',DD_ACTIVATION_QA:qa?'enabled':'off'};
 const rpc=async(method,params,who=principal)=>{const r=await labFetch(new Request(origin+'/mcp',{method:'POST',headers:{'Content-Type':'application/json','oai-authenticated-user-id':who},body:JSON.stringify({jsonrpc:'2.0',id:1,method,params})}),env);return {status:r.status,...await r.json()}};
 const call=(name,args)=>rpc('tools/call',{name,arguments:args});
 const browserFetch=(path,init={})=>labFetch(new Request(origin+path,{...init,headers:{...init.headers,'oai-authenticated-user-id':principal,...(init.method==='POST'?{'origin':origin,'sec-fetch-site':'same-origin','x-dotdock-request':'generic-v1'}:{})}}),env);
 const bpost=async(path,body)=>{const r=await browserFetch(path,{method:'POST',headers:{'content-type':'application/json'},body:JSON.stringify(body)});return {status:r.status,...await r.json()}};
 let signed=0,events=0,claim,unblock,done=false,checkEntered=false;const gate=new Promise(r=>unblock=r);
 const sender=makeTrustedSender({key,owner,scope,allowedHosts:new Set([host]),resolve:async()=>['1.1.1.1'],post:async(u,b,h,pin)=>{
  assert.equal(u.hostname,host);assert.equal(pin,'1.1.1.1');
  assert.equal(h['webhook-signature'],'v1,'+createHmac('sha256',secret).update(h['webhook-id']+'.'+h['webhook-timestamp']+'.').update(b).digest('base64'));
  const x=JSON.parse(b);signed++;
  if(x.type==='verification')return {status:200,contentType:'application/json',bodyB64:Buffer.from(JSON.stringify({challenge:wrongEcho?'invalid':x.challenge})).toString('base64')};
  events++;assert.deepEqual(Object.keys(x.data),['request_id']);assert.ok(!b.toString().includes('fixture public question'));assert.equal(x.name,'dotdock.request_ready');
  if(holdEvent)await gate;
  const c=await call('claim_pending_generic',{request_id:x.data.request_id});claim=c.result?.structuredContent?.requests[0];if(qa&&claim){assert.equal(claim.source,'qa_synthetic');assert.equal(claim.owner_browser_explicit_submit,false);assert.equal(claim.qa_synthetic,true);assert.equal(claim.transcript,'Compare Earth, Mars and Jupiter diameters in a bar chart.');assert.equal((await call('publish_generic_view',{request_id:claim.request_id,claim_id:claim.claim_id,view})).result.structuredContent.state,'ready');}return {status:200,contentType:'application/json',bodyB64:Buffer.from('{}').toString('base64')};
 }});
 const qaAPI=async(op,extra={},k=key,headers={})=>{const v={owner,scope,op,time:Date.now(),nonce:rand(),...extra};const a={...v,proof:createHmac('sha256',k).update('dd-helper-api-v1\0'+JSON.stringify(v)).digest('hex')};const r=await labFetch(new Request(origin+'/api/commission/'+op.replace('_','-'),{method:'POST',headers:{'content-type':'application/json',...headers},body:JSON.stringify(a)}),env);return {status:r.status,...await r.json()};};
 const poll=()=>pollTrustedHelper({key,owner,scope,siteOrigin:origin,send:sender,randomId:rand,expires:Date.now()+10000,oneRequest:true,qa,renderQA:qa?async(v,end)=>{const {renderQA}=await import('../../dotdock/event-gateway/qa-native-renderer.mjs');const wrong=await qaAPI('qa_ack',{request_id:claim.request_id,view_digest:'f'.repeat(64)});assert.equal(wrong.status,400);return renderQA(v,end)}:null,authFetch:async(url,init)=>{if(holdCheck&&url.pathname.endsWith("/check")){checkEntered=true;await gate;}return labFetch(new Request(url,init),env)},sleep:ms=>new Promise(r=>setTimeout(r,Math.min(ms,30)))}).finally(()=>done=true);
 const state=()=>({signed,events,claim,done,checkEntered});
 return {sql,env,rpc,call,browserFetch,bpost,poll,state,unblock,end,id,qaAPI};
}
const view={version:1,view_id:'fixture',title:'Test dashboard',nodes:[{type:'text',text:'Public example'}]};
{
 const f=setup();
 assert.equal((await f.bpost('/api/request-nonce',{})).status,410);
 assert.equal((await f.rpc('events/subscribe',params,'wrong-owner')).status,401);
 // Pre-existing request cannot be replayed. Exact stale ID deliberately seeded before subscribe.
 const old=rand();f.sql.prepare("INSERT INTO generic_requests(scope,owner_hash,request_id,submission_id,nonce_hash,created_ms,expires_ms,state,source,action) VALUES(?,?,?,?,?,?,?,'cancelled','typed','ask_dot')").run(scope,owner,old,rand(),rand(),Date.now()-1000,f.end);
 const helper=f.poll(),sub=await f.rpc('events/subscribe',params);
 assert.ok(/^sub_[a-f0-9]{64}$/.test(sub.result?.id));assert.equal(sub.result.refreshBefore,new Date(f.end).toISOString());assert.equal(f.state().events,0);
 assert.equal(f.sql.prepare('SELECT state FROM dd_activation').get().state,'armed');assert.ok(!JSON.stringify(f.sql.prepare('SELECT * FROM dd_activation').get()).includes(delivery.secret));
 assert.deepEqual((await f.call('claim_pending_generic',{request_id:old})).result.structuredContent.requests,[]);
 assert.deepEqual((await f.call('claim_pending_generic',{})).result.structuredContent.requests,[]);
 const transport=makeLiveTransport({sessionEnd:f.end,fetcher:f.browserFetch,wait:async(ms,signal)=>{await new Promise(r=>setTimeout(r,20));if(signal.aborted)throw Error('cancelled')}});
 let rendered=null;
 const submit=transport('fixture public question',{signal:new AbortController().signal,generation:1,source:'native_voice',renderView:raw=>{rendered=JSON.parse(raw);return true}});
 for(let i=0;i<100&&!f.state().claim;i++)await new Promise(r=>setTimeout(r,20));
 const c=f.state().claim;assert.equal(c?.transcript,'fixture public question');assert.equal(c.owner_browser_explicit_submit,true);
 assert.equal((await f.bpost('/api/request-nonce',{})).status,410);
 assert.deepEqual((await f.call('claim_pending_generic',{request_id:c.request_id})).result.structuredContent.requests,[]);
 assert.equal((await f.call('publish_generic_view',{request_id:c.request_id,claim_id:c.claim_id,view})).result.structuredContent.state,'ready');
 assert.equal(await submit,true);assert.deepEqual(rendered,view);assert.deepEqual(await helper,{state:'completed'});
 assert.equal(f.state().events,1);assert.equal(f.state().signed,2);
 const row=f.sql.prepare('SELECT state,iv,ciphertext FROM dd_activation').get();assert.deepEqual({...row},{state:'used',iv:null,ciphertext:null});assert.equal(f.sql.prepare('SELECT state FROM dd_activation_outbox').get().state,'delivered');assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM dd_commission_jobs').get().n,0);
 const unsubscribe={name:params.name,arguments:{},delivery:{mode:'webhook',url:delivery.url}};
 assert.deepEqual((await f.rpc('events/unsubscribe',unsubscribe)).result,{});
 let task;worker.scheduled(null,f.env,{waitUntil:p=>task=p});await task;assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM dd_activation').get().n,0);
 console.log('PASS actual generated Worker + exact regular browser transport: verified subscription, one native voice Stop, signed opaque event, exact claim, generated ViewSpec/render+ACK, no replay, revoke and encrypted secret removed. Synthetic provider only.');
}
{
 const f=setup({wrongEcho:true});const helper=f.poll();const sub=await f.rpc('events/subscribe',params);assert.equal(sub.error.code,-32015);assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM dd_activation').get().n,0);assert.equal((await f.bpost('/api/request-nonce',{})).status,410);assert.equal(f.state().events,0);await helper;
 console.log('PASS invalid signed challenge response cannot activate or accept browser request.');
}

{
 const f=setup({holdCheck:true}),helper=f.poll();helper.catch(()=>{});
 const sub=await f.rpc('events/subscribe',params);assert.ok(sub.result?.id);
 const n=await f.bpost('/api/request-nonce',{});assert.equal(n.status,200);
 const a={nonce:n.nonce,submission_id:rand(),transcript:'fixture public question',source:'native_voice',consent:true};
 const [x,y]=await Promise.all([f.bpost('/api/requests',a),f.bpost('/api/requests',{...a,submission_id:rand()})]);
 assert.equal([x,y].filter(z=>z.status===202).length,1);
 const id=[x,y].find(z=>z.status===202).request_id;
 for(let i=0;i<100&&!f.state().checkEntered;i++)await new Promise(r=>setTimeout(r,20));
 assert.equal(f.state().checkEntered,true);
 const cn=await f.bpost('/api/request-nonce',{purpose:'cancel',request_id:id});assert.equal(cn.status,200);
 assert.equal((await f.bpost('/api/request-cancel',{request_id:id,nonce:cn.nonce})).state,'cancelled');
 f.unblock();await assert.rejects(helper,/site_auth_or_response/);assert.equal(f.state().events,0);
 assert.equal(f.sql.prepare('SELECT state FROM dd_activation_outbox').get().state,'dead');
 assert.equal(f.sql.prepare('SELECT transcript FROM generic_requests WHERE request_id=?').get(id).transcript,null);
 assert.deepEqual((await f.call('claim_pending_generic',{request_id:id})).result.structuredContent.requests,[]);
 // Explicit exact cleanup works after disabling live flags; wrong ID rejected.
 f.env.DD_ACTIVATION_MODE='off';f.env.DD_COMMISSION_MODE='off';f.env.GENERIC_MODE='discovery';
 f.env.DD_ACTIVATION_CLEANUP='enabled';f.env.DD_ACTIVATION_CLEANUP_ID=f.id;f.env.DD_ACTIVATION_CLEANUP_EXPIRES_MS=String(Date.now()+50000);
 assert.equal((await f.call('clear_activation_commission',{commission_id:rand()})).error.code,-32602);
 const clear=await f.call('clear_activation_commission',{commission_id:f.id});assert.deepEqual(clear.result.structuredContent,{state:'erased',records_remaining:false,outbox_remaining:false});
 assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM dd_activation').get().n,0);assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM generic_requests WHERE request_id=?').get(id).n,0);
 console.log('PASS concurrent Stop submits exactly once, cancel before event preflight prevents outbound event, exact stale claim denied, owner cleanup after disable erases exact request.');
}
{
 const f=setup({holdEvent:true}),helper=f.poll();helper.catch(()=>{});
 const sub=await f.rpc('events/subscribe',params);assert.ok(sub.result?.id);
 const n=await f.bpost('/api/request-nonce',{}),req=await f.bpost('/api/requests',{nonce:n.nonce,submission_id:rand(),transcript:'fixture public question',source:'native_voice',consent:true});
 for(let i=0;i<100&&!f.state().events;i++)await new Promise(r=>setTimeout(r,20));
 assert.equal(f.state().events,1);
 await f.rpc('events/unsubscribe',{name:params.name,arguments:{},delivery:{mode:'webhook',url:delivery.url}});
 f.unblock();await assert.rejects(helper,/site_auth_or_response/);
 assert.equal(f.state().claim,undefined);assert.equal(f.sql.prepare('SELECT transcript FROM generic_requests WHERE request_id=?').get(req.request_id).transcript,null);
 console.log('PASS unsubscribe after network-send boundary cannot expose transcript or allow exact claim; no repeat event.');
}

{
 const normal=setup();assert.equal((await normal.qaAPI('qa_submit')).status,400);
 const f=setup({qa:true});
 assert.equal((await f.qaAPI('qa_submit')).state,'awaiting_activation');
 assert.equal((await f.qaAPI('qa_submit',{},Buffer.alloc(32,0))).status,400);
 assert.equal((await f.qaAPI('qa_submit',{text:'arbitrary prompt'})).status,400);
 assert.equal((await f.qaAPI('qa_submit',{},key,{origin})).status,403);
 const helper=f.poll(),sub=await f.rpc('events/subscribe',params);assert.ok(sub.result?.id);
 assert.equal((await f.bpost('/api/request-nonce',{})).status,410);
 const page=await f.browserFetch('/');assert.ok((await page.text()).includes('data-live-end="0"'));
 assert.deepEqual(await helper,{state:'qa_completed'});
 const claim=f.state().claim;assert.equal(claim.source,'qa_synthetic');assert.equal(claim.owner_browser_explicit_submit,false);
 assert.equal(f.state().events,1);
 const duplicate=await f.qaAPI('qa_submit');assert.equal(duplicate.request_id,claim.request_id);assert.equal(f.state().events,1);
 assert.equal((await f.qaAPI('qa_state',{request_id:rand()})).status,400);
 const r=f.sql.prepare('SELECT state,transcript,view FROM generic_requests WHERE request_id=?').get(claim.request_id);assert.deepEqual({...r},{state:'acknowledged',transcript:null,view:null});
 assert.equal(f.sql.prepare('SELECT qa_synthetic FROM dd_activation_outbox').get().qa_synthetic,1);
 console.log('PASS explicit synthetic QA only: fixed prompt, no forged owner browser, real native LVGL host frame, digest-bound ACK, one event, wrong key/text/origin/ID/digest denied, browser route offline.');
 const clearKey=Buffer.alloc(32,9),clearEnd=Date.now()+60000;
 Object.assign(f.env,{DD_QA_CLEAR_MODE:'enabled',DD_QA_CLEAR_ID:f.id,DD_QA_CLEAR_KEY_HEX:clearKey.toString('hex'),DD_QA_CLEAR_EXPIRES_MS:String(clearEnd)});
 const clear=async(id=f.id,k=clearKey,headers={},extra={})=>{const v={owner,scope,op:'cleanup_qa',time:Date.now(),nonce:rand(),commission_id:id,expires:clearEnd,...extra};const proof=createHmac('sha256',k).update('dd-qa-cleanup-v1\0'+JSON.stringify(v)).digest('hex');const r=await labFetch(new Request(origin+'/api/commission/cleanup-qa',{method:'POST',headers:{'content-type':'application/json',...headers},body:JSON.stringify({...v,proof})}),f.env);return {status:r.status,...await r.json()}};
 assert.equal((await clear()).status,403); // even owner helper cannot clean active QA
 await f.rpc('events/unsubscribe',{name:params.name,arguments:{},delivery:{mode:'webhook',url:delivery.url}});
 Object.assign(f.env,{DD_ACTIVATION_MODE:'off',DD_ACTIVATION_QA:'off',DD_COMMISSION_MODE:'off',DD_COMMISSION_VERIFY_ONLY:'off',EVENT_DISCOVERY_PROBE:'false',GENERIC_MODE:'discovery'});
 assert.equal((await clear(rand())).status,400);assert.equal((await clear(f.id,key)).status,400);assert.equal((await clear(f.id,clearKey,{origin})).status,403);assert.equal((await clear(f.id,clearKey,{'oai-authenticated-user-id':'wrong-owner'})).status,401);assert.equal((await clear(f.id,clearKey,{}, {scope:'f'.repeat(32)})).status,400);
 const unrelatedScope='f'.repeat(32),unrelatedId=rand();
 f.sql.prepare('INSERT INTO dd_commission_attempts VALUES(?,?,?)').run(scope,unrelatedId,clearEnd);
 f.sql.prepare('INSERT INTO dd_commission_proof VALUES(?,?,?,?,?,?)').run(unrelatedScope,owner,unrelatedId,Date.now(),1,clearEnd);
 const replayCount=f.sql.prepare('SELECT COUNT(*) n FROM dd_commission_replays').get().n;
 // Incomplete/wrong state must not remove anything.
 f.sql.prepare("UPDATE generic_requests SET state='cancelled' WHERE request_id=?").run(claim.request_id);assert.equal((await clear()).status,400);
 f.sql.prepare("UPDATE generic_requests SET state='acknowledged' WHERE request_id=?").run(claim.request_id);
 f.sql.prepare('UPDATE dd_activation SET qa_synthetic=0').run();assert.equal((await clear()).status,400);f.sql.prepare('UPDATE dd_activation SET qa_synthetic=1').run();
 const ok=await clear();assert.deepEqual(ok,{status:200,state:'cleared',activation:1,outbox:1,request:1,session:1,proof:1,attempt:1,replays_retained:true});
 assert.equal(f.sql.prepare('SELECT COUNT(*) n FROM dd_commission_replays').get().n,replayCount);assert.equal(f.sql.prepare('SELECT commission_id FROM dd_commission_attempts').get().commission_id,unrelatedId);
 assert.equal(f.sql.prepare('SELECT commission_id FROM dd_commission_proof').get().commission_id,unrelatedId);
 assert.deepEqual(await clear(),{status:200,state:'cleared',activation:0,outbox:0,request:0,session:0,proof:0,attempt:0,replays_retained:true});
 console.log('PASS exact service-only revoked+acknowledged synthetic QA cleanup, wrong gate/key/owner/id/scope/state and browser denied; unrelated proofs/attempts and unscoped replay retained; idempotent absent.');

}
