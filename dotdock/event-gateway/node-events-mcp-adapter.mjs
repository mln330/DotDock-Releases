// Offline MCP event method adapter. No HTTP server, no auth-header parsing, no network at import.
// Trusted integration authenticates raw transport and creates ctx, then calls this method.
// Use existing owner-private MCP tools/discovery adapter separately; do not expose a public URL sender.
const exact=(o,req,opt=[])=>o&&typeof o==='object'&&!Array.isArray(o)&&req.every(k=>Object.hasOwn(o,k))&&Object.keys(o).every(k=>req.includes(k)||opt.includes(k));
const validId=x=>x===null||typeof x==='string'&&x.length<=64||Number.isSafeInteger(x);
const rpc=(id,result)=>({jsonrpc:'2.0',id,result});
const error=(id,code,message,data)=>({jsonrpc:'2.0',id,error:{code,message,...(data?{data}:{})}});
export function makeEventsHandler({registry,authorizeOwner,send}){
 if(!registry||typeof authorizeOwner!=='function'||typeof send!=='function')throw Error('configuration');
 return async function handle(ctx,raw){
  // Authentication is independently required on every event method, including catalog.
  // ctx must be verified by the platform adapter; never pass JSON/body/header as ctx.
  if(!authorizeOwner(ctx))return error(null,-32001,'Unauthorized');
  if(typeof raw!=='string'||Buffer.byteLength(raw,'utf8')>8192)return error(null,-32700,'Invalid request');
  let q;try{q=JSON.parse(raw)}catch{return error(null,-32700,'Invalid JSON')}
  if(!exact(q,['jsonrpc','id','method'],['params'])||q.jsonrpc!=='2.0'||!validId(q.id)||typeof q.method!=='string')return error(null,-32600,'Invalid request');
  const p=q.params??{};
  if(!p||typeof p!=='object'||Array.isArray(p)||Object.hasOwn(p,'_meta')&&(p._meta===null||typeof p._meta!=='object'||Array.isArray(p._meta)))return error(q.id,-32602,'Invalid params');
  // Standard metadata is ignored; never merge/copy nested keys, echo or store it.
  const params=Object.create(null);for(const k of Object.keys(p))if(k!=='_meta')params[k]=p[k];
  try{
   if(q.method==='server/discover'&&Object.keys(params).length===0)return rpc(q.id,{resultType:'complete',supportedVersions:['2026-07-28'],capabilities:{events:{}}});
   if(q.method==='initialize'&&exact(params,['protocolVersion','capabilities','clientInfo']))return rpc(q.id,{protocolVersion:'2025-03-26',capabilities:{events:{}},serverInfo:{name:'dotdock-events-offline',version:'0.1'}});
   if(q.method==='events/list'&&Object.keys(params).length===0)return rpc(q.id,{events:[registry.eventDefinition]});
   if(q.method==='events/subscribe')return rpc(q.id,await registry.subscribe(ctx,params,send));
   if(q.method==='events/unsubscribe')return rpc(q.id,registry.unsubscribe(ctx,params));
   return error(q.id,-32601,'Unsupported event method');
  }catch(e){
   if(e?.message==='callback_endpoint_error')return error(q.id,-32015,'Callback verification failed',{reason:'challenge_failed'});
   if(e?.message==='rate_limited')return error(q.id,-32000,'Rate limited');
   if(e?.message==='unauthorized')return error(q.id,-32001,'Unauthorized');
   return error(q.id,-32602,'Subscription rejected');
  }
 };
}
