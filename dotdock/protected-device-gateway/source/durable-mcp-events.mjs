// Candidate Site server adapter. Use only identity from verified provider
// dispatcher, never client-provided owner headers or public HTTP calls.
import {definition} from './durable-events.mjs';import {ownerScope} from './identity.mjs';
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
export async function durableEventMcp({req,body,ownerSecret,origin,resolvePlatformPrincipal,events,resolvePairedBox,recordStage=async()=>{},enabled=false}){
 const stage=async(owner,box,name)=>{try{await recordStage(owner,box,name)}catch{console.log('DD event diagnostic write failed',name)}};
 const id=body?.id??null;const response=result=>({jsonrpc:'2.0',id,result});const error=()=>({jsonrpc:'2.0',id,error:{code:-32000,message:'denied'}});
 try{console.log('DD event MCP entry');if(!enabled||body?.jsonrpc!=='2.0'||!events)return error();const p=await resolvePlatformPrincipal(req);if(p?.verified!==true)return error();const owner=await ownerScope(p.subject,ownerSecret,origin);
  if(body.method==='events/list')return response({events:[definition]});
  const box=await resolvePairedBox(owner);if(typeof box!=='string'||!/^[a-f0-9]{32}$/.test(box))return error();await stage(owner,box,body.method==='events/subscribe'?'subscribe_entry':'unsubscribe_entry');const a=body.params;console.log('DD event parameters',JSON.stringify({nameMatch:a?.name===definition.name,argumentKeys:Object.keys(a?.arguments??{}),deliveryKeys:Object.keys(a?.delivery??{}),hasCursor:a?.cursor!=null}));if(!a||a.name!==definition.name||!exact(a.arguments??{},[])||!a.delivery){await stage(owner,box,'params_denied');return error()}
  if(body.method==='events/subscribe'){if(a.cursor!==undefined&&a.cursor!==null){await stage(owner,box,'cursor_denied');return error()}await stage(owner,box,'subscribe');return response(await events.subscribe(owner,box,a.delivery,name=>stage(owner,box,name)));}
  if(body.method==='events/unsubscribe'&&exact(a.delivery,['mode','url'])&&a.delivery.mode==='webhook'){const result=await events.unsubscribe(owner,box,a.delivery.url);await stage(owner,box,'unsubscribe_ok');return response(result)}
  await stage(owner,box,'unsubscribe_shape_denied');return error();
 }catch(e){console.log('DD event MCP failure',e?.name??'Error');return error()}
}
