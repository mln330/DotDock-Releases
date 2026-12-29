import {ownerPairingWeb} from './owner-pairing-web.mjs';
import {pairedTools,pairedDevice,pairedOwner} from './paired-mailbox.mjs';
import {eventCatalogEnabled,eventControlEnabled,ownerEventControl,helperEventControl,revokePairedEvent} from './paired-event-control.mjs';
import {pairingEnabled,pairingTools,pairingMcp,pairingDevice} from './pairing-routes.mjs';
// Candidate single-Site synthetic commissioning only. No real status or account data.
// All unknown routes are denied. A public audience is NOT approved by this file.
const enc=new TextEncoder(),MAX_BODY=2048,SKEW=30000,TTL=120000;
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
const tohex=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
const obj=(a,k)=>a&&typeof a==='object'&&!Array.isArray(a)&&Object.keys(a).sort().join(',')===k.slice().sort().join(',');
const integer=Number.isSafeInteger;
const resp=(value,status=200)=>new Response(JSON.stringify(value),{status,headers:{'Content-Type':'application/json','Cache-Control':'no-store','X-Content-Type-Options':'nosniff','Referrer-Policy':'no-referrer'}});
const deny=(status=403)=>resp({error:'denied'},status);
async function sha(s){return tohex(await crypto.subtle.digest('SHA-256',enc.encode(s)));}
async function sign(key,text){
 const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 return tohex(await crypto.subtle.sign('HMAC',k,enc.encode(text)));
}
function constant(a,b){
 if(!hex(a,64)||!hex(b,64))return false;let x=0;for(let i=0;i<64;i++)x|=a.charCodeAt(i)^b.charCodeAt(i);return x===0;
}
async function body(req,max=MAX_BODY){
 const len=req.headers.get('content-length');if(len!==null&&(!/^\d+$/.test(len)||Number(len)>max))throw Error('body bounds');
 if(req.headers.get('content-type')!=='application/json'||!req.body)throw Error('content type');
 const reader=req.body.getReader();let total=0;const chunks=[];
 try{for(;;){const {done,value}=await reader.read();if(done)break;total+=value.byteLength;if(total>max){await reader.cancel();throw Error('body bounds');}chunks.push(value);}}
 finally{reader.releaseLock();}
 const b=new Uint8Array(total);let i=0;for(const chunk of chunks){b.set(chunk,i);i+=chunk.length;}
 return JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(b));
}
function cfg(e,now){
 if(!['bootstrap','synthetic'].includes(e.DD_MODE)||!hex(e.DD_SCOPE,32))return null;
 const expires=Number(e.DD_EXPIRES);if(!integer(expires)||expires<=now||expires-now>3600000)return null;
 let origin;try{origin=new URL(e.DD_ORIGIN);}catch{return null;}
 if(origin.protocol!=='https:'||origin.origin!==e.DD_ORIGIN)return null;
 if(e.DD_MODE==='bootstrap')return e.DD_PRIVATE_BOOTSTRAP==='true'?{mode:e.DD_MODE,scope:e.DD_SCOPE,origin:origin.origin}:null;
 if(!hex(e.DD_OWNER_HASH,64))return null;
 if(e.DD_PAIR_EVENT_MODE!==undefined&&(e.DD_PAIR_EVENT_MODE!=='synthetic_one_request'||e.DD_PAIR_MODE!=='synthetic'))return null;
 if(e.DD_PAIR_MODE!==undefined){if(e.DD_PAIR_MODE!=='synthetic'||!hex(e.DD_PAIR_WRAP,64))return null;return {mode:e.DD_MODE,scope:e.DD_SCOPE,owner:e.DD_OWNER_HASH,expires,origin:origin.origin};}
 if(!hex(e.DD_BOX,32)||!hex(e.DD_READ_KEY,64)||!hex(e.DD_SYNTH_KEY,64))return null;
 return {mode:e.DD_MODE,scope:e.DD_SCOPE,owner:e.DD_OWNER_HASH,box:e.DD_BOX,reader:e.DD_READ_KEY,synthetic:e.DD_SYNTH_KEY,expires,origin:origin.origin};
}
async function principal(req,c){
 const p=req.headers.get('oai-authenticated-user-id');if(!p||p.length>128||/[\x00-\x1f\x7f]/.test(p))return null;
 const h=await sha('dotdock/single-site/owner/v1:'+c.scope+':'+p);
 return c.mode==='bootstrap'||constant(h,c.owner)?h:null;
}
const mcp=(id,r)=>resp({jsonrpc:'2.0',id,result:r});
const err=(id)=>resp({jsonrpc:'2.0',id,error:{code:-32602,message:'Denied or invalid request'}});
const result=x=>({content:[{type:'text',text:JSON.stringify(x)}]});
const specs=[
 {name:'get_owner_binding',description:'Private-bootstrap identity receipt only, no credentials.',inputSchema:{type:'object',properties:{},additionalProperties:false}},
 {name:'publish_public_synthetic_dashboard',description:'Publish a fixed synthetic commissioning view only. Never private data, account status, arbitrary text or actions.',inputSchema:{type:'object',properties:{sample:{type:'integer',enum:[1,2]}},required:['sample'],additionalProperties:false}},
 {name:'get_synthetic_receipt',description:'Read synthetic mailbox sequence and digest only.',inputSchema:{type:'object',properties:{},additionalProperties:false}},
 {name:'claim_synthetic_device_request',description:'Claim the exact fixed synthetic request created by a physical commissioning device. No real data, voice or external actions; manual supervised wake only.',inputSchema:{type:'object',properties:{request_id:{type:'string'}},required:['request_id'],additionalProperties:false}},
 {name:'publish_synthetic_device_reply',description:'Publish one fixed synthetic reply for the exact claimed device request; no private data or arbitrary content.',inputSchema:{type:'object',properties:{request_id:{type:'string'}},required:['request_id'],additionalProperties:false}}
];
const rows=[
 {version:2,view_id:'qa-view-a',title:'Secure device test A',nodes:[{type:'hero',icon:'check',label:'Synthetic transport',value:'A',detail:'No account data'}]},
 {version:2,view_id:'qa-view-b',title:'Secure device test B',nodes:[{type:'hero',icon:'check',label:'Synthetic transport',value:'B',detail:'Different verified frame'}]}
];
async function seal(c,seq,now,raw){
 const iv=crypto.getRandomValues(new Uint8Array(12)),expires=Math.min(now+TTL,c.expires);
 const aad=JSON.stringify([1,c.box,seq,now,expires]),key=await crypto.subtle.importKey('raw',bytes(c.synthetic),'AES-GCM',false,['encrypt']);
 const combined=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:enc.encode(aad),tagLength:128},key,enc.encode(raw)));
 return JSON.stringify([1,c.box,seq,now,expires,tohex(iv),tohex(combined.slice(0,-16)),tohex(combined.slice(-16))]);
}
async function handleMcp(req,env,c,now){
 if(req.method!=='POST')return deny(401);const owner=await principal(req,c);if(!owner)return deny(401);
 let q;try{q=await body(req,eventControlEnabled(env,c,now)?8192:MAX_BODY);}catch{return deny(400);}
 const id=q?.id??null;if(q?.jsonrpc!=='2.0'||typeof q.method!=='string'||!(id===null||typeof id==='string'&&id.length<=64||integer(id)))return deny(400);
 if(q.method==='server/discover')return mcp(id,{resultType:'complete',supportedVersions:['2026-07-28'],capabilities:{tools:{},...(eventCatalogEnabled(env,c,now)?{events:{}}:{})}});
 if(['events/list','events/subscribe','events/unsubscribe'].includes(q.method)){if(!eventCatalogEnabled(env,c,now)||(q.method!=='events/list'&&!eventControlEnabled(env,c,now)))return err(id);const p=q.params??{};if(!p||typeof p!=='object'||Array.isArray(p)||('_meta' in p&&(!p._meta||typeof p._meta!=='object'||Array.isArray(p._meta))))return err(id);const {_meta,...args}=p;try{return mcp(id,await ownerEventControl(env,c,owner,q.method,args));}catch{return resp({jsonrpc:'2.0',id,error:{code:-32015,message:'Paired event callback not commissioned'}});}}
 if(q.method==='tools/list')return mcp(id,{tools:c.mode==='bootstrap'?[specs[0]]:(pairingEnabled(env,c)?[...pairingTools,...pairedTools]:specs.slice(1))});
 if(q.method!=='tools/call'||!q.params)return err(id);
 const name=q.params.name,a=q.params.arguments??{};
 if(c.mode==='bootstrap'&&name==='get_owner_binding'&&obj(a,[]))return mcp(id,result({owner_hash:await principal(req,c)}));
 if(c.mode!=='synthetic')return err(id);
 if(pairingTools.some(s=>s.name===name)){try{const value=await pairingMcp(env,c,owner,name,a,now);if(name==='revoke_synthetic_pairing'&&value.phase==='revoked')await revokePairedEvent(env,c,a.pair_id);return mcp(id,result(value));}catch{return err(id);}}
 if(pairingEnabled(env,c)){if(!pairedTools.some(s=>s.name===name))return err(id);try{return mcp(id,result(await pairedOwner(env,c,owner,name,a,now)));}catch{return err(id);}}
 if(name==='get_synthetic_receipt'&&obj(a,[])){
   const row=await env.DB.prepare('SELECT seq,expires,wire FROM mailbox WHERE box=?').bind(c.box).first();
   return mcp(id,result(row&&row.expires>now?{state:'ready',seq:row.seq,digest:await sha(row.wire)}:{state:'empty'}));
 }
 let sample=a.sample,replyId=null;
 if(name==='claim_synthetic_device_request'||name==='publish_synthetic_device_reply'){
   if(!obj(a,['request_id'])||!hex(a.request_id,32))return err(id);
   const row=await env.DB.prepare('SELECT request_id,sample,expires,state FROM request WHERE box=?').bind(c.box).first();
   if(!row||row.request_id!==a.request_id||row.expires<=now)return err(id);
   if(name==='claim_synthetic_device_request'){
     if(row.state!=='pending')return err(id);
     const claim=await env.DB.prepare("UPDATE request SET state='claimed' WHERE box=? AND request_id=? AND state='pending'").bind(c.box,a.request_id).run();
     if(claim.meta.changes!==1)return err(id);
     return mcp(id,result({request_id:a.request_id,sample:row.sample,question:row.sample===1?'Synthetic test A: show a confirmation card.':'Synthetic test B: show a different confirmation card.'}));
   }
   if(row.state!=='claimed')return err(id);
   const reserved=await env.DB.prepare("UPDATE request SET state='publishing' WHERE box=? AND request_id=? AND state='claimed'").bind(c.box,a.request_id).run();
   if(reserved.meta.changes!==1)return err(id);
   sample=row.sample;replyId=a.request_id;
 } else if(name!=='publish_public_synthetic_dashboard'||!obj(a,['sample'])||![1,2].includes(a.sample))return err(id);
 const old=await env.DB.prepare('SELECT seq FROM mailbox WHERE box=?').bind(c.box).first(),seq=(old?.seq??0)+1;
 if(!integer(seq)||seq>100)return err(id);
 const wire=await seal(c,seq,now,JSON.stringify(rows[sample-1])),expires=Math.min(now+TTL,c.expires);
 const changed=await env.DB.prepare('INSERT INTO mailbox(box,seq,expires,wire) VALUES(?,?,?,?) ON CONFLICT(box) DO UPDATE SET seq=excluded.seq,expires=excluded.expires,wire=excluded.wire WHERE mailbox.seq=?').bind(c.box,seq,expires,wire,seq-1).run();
 if(changed.meta.changes!==1)return err(id);
 if(replyId){
   const done=await env.DB.prepare("UPDATE request SET state='complete' WHERE box=? AND request_id=? AND state='publishing'").bind(c.box,replyId).run();
   if(done.meta.changes!==1)return err(id);
 }
 return mcp(id,result({state:'ready',seq,expires,digest:await sha(wire),...(replyId?{request_id:replyId}:{})}));
}
async function deviceRequest(req,env,c,now){
 if(c.mode!=='synthetic'||req.method!=='POST')return deny();
 let a;try{a=await body(req);}catch{return deny(400);}
 if(!obj(a,['box','ts','nonce','proof','sample'])||a.box!==c.box||!integer(a.ts)||Math.abs(now-a.ts)>SKEW||!hex(a.nonce,32)||!hex(a.proof,64)||![1,2].includes(a.sample))return deny();
 const proof=await sign(c.reader,'request\n'+a.box+'\n'+a.ts+'\n'+a.nonce+'\n'+a.sample);
 if(!constant(proof,a.proof))return deny();
 await env.DB.prepare('DELETE FROM nonce WHERE box=? AND expires<=?').bind(c.box,now).run();
 const count=await env.DB.prepare('SELECT COUNT(*) AS count FROM nonce WHERE box=?').bind(c.box).first();
 if(count.count>=64)return deny(429);
 const add=await env.DB.prepare('INSERT OR IGNORE INTO nonce(box,nonce,expires) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM nonce WHERE box=?)<64').bind(c.box,a.nonce,now+2*SKEW,c.box).run();
 if(add.meta.changes!==1)return deny();
 const rid=tohex(crypto.getRandomValues(new Uint8Array(16)));
 const changed=await env.DB.prepare("INSERT INTO request(box,request_id,sample,expires,state) VALUES(?,?,?,?,'pending') ON CONFLICT(box) DO UPDATE SET request_id=excluded.request_id,sample=excluded.sample,expires=excluded.expires,state='pending' WHERE request.expires<=? OR request.state='complete'").bind(c.box,rid,a.sample,Math.min(now+TTL,c.expires),now).run();
 if(changed.meta.changes!==1)return deny(409);
 return resp({state:'pending',request_id:rid},202);
}
async function deviceRead(req,env,c,now){
 if(c.mode!=='synthetic'||req.method!=='POST')return deny();
 let a;try{a=await body(req);}catch{return deny(400);}
 if(!obj(a,['box','ts','nonce','proof'])||a.box!==c.box||!integer(a.ts)||Math.abs(now-a.ts)>SKEW||!hex(a.nonce,32)||!hex(a.proof,64))return deny();
 const proof=await sign(c.reader,'read\n'+a.box+'\n'+a.ts+'\n'+a.nonce);
 if(!constant(proof,a.proof))return deny();
 // Atomic nonce guard refuses replay; bounded recent history. No other box accessible.
 await env.DB.prepare('DELETE FROM nonce WHERE box=? AND expires<=?').bind(c.box,now).run();
 const n=await env.DB.prepare('SELECT COUNT(*) AS count FROM nonce WHERE box=?').bind(c.box).first();
 if(n.count>=64)return deny(429);
 const add=await env.DB.prepare('INSERT OR IGNORE INTO nonce(box,nonce,expires) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM nonce WHERE box=?)<64').bind(c.box,a.nonce,now+2*SKEW,c.box).run();
 if(add.meta.changes!==1)return deny();
 const row=await env.DB.prepare('SELECT seq,expires,wire FROM mailbox WHERE box=?').bind(c.box).first();
 if(!row||row.expires<=now)return resp({state:'empty'},404);
 return new Response(row.wire,{headers:{'Content-Type':'application/json','Cache-Control':'no-store','X-Content-Type-Options':'nosniff'}});
}
export default {async fetch(req,env){
 const now=Date.now(),c=cfg(env,now);if(!c)return deny(410);
 const url=new URL(req.url);if(url.origin!==c.origin||url.search)return deny();
 try{
  if(url.pathname==='/mcp')return await handleMcp(req,env,c,now);
  if(url.pathname==='/pair'||url.pathname.startsWith('/pair/'))return await ownerPairingWeb(req,env,c,await principal(req,c),body,now);
  if(['/device/event/pull','/device/event/receipt'].includes(url.pathname)){if(req.method!=='POST'||!eventControlEnabled(env,c,now)||req.headers.has('origin')||req.headers.has('sec-fetch-site')||req.headers.has('sec-fetch-mode'))return deny();try{return resp(await helperEventControl(env,c,url.pathname,await body(req,8192),now));}catch{return deny();}}
  if(['/device/pair/response','/device/pair/confirm','/device/pair/state'].includes(url.pathname)){if(req.method!=='POST'||!pairingEnabled(env,c))return deny();try{return resp(await pairingDevice(env,c,url.pathname,await body(req),now));}catch{return deny();}}
  if(pairingEnabled(env,c)&&['/device/read','/device/request'].includes(url.pathname)){
    if(req.method!=='POST')return deny();try{const p=await pairedDevice(env,c,url.pathname,await body(req),now);return p.wire?new Response(p.wire,{headers:{'Content-Type':'application/json','Cache-Control':'no-store','X-Content-Type-Options':'nosniff'}}):resp(p.value,p.status);}catch{return deny();}
  }
  if(url.pathname==='/device/read')return await deviceRead(req,env,c,now);
  if(url.pathname==='/device/request')return await deviceRequest(req,env,c,now);
  if(url.pathname==='/'&&req.method==='GET'){
    if(!await principal(req,c))return deny(401);
    return resp({mode:c.mode,note:'Synthetic commissioning only'});
  }
  return deny(404);
 }catch{return deny(400);}
}};
