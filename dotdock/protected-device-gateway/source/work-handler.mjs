// Intended for a separately host-bound protected device gateway.
// No live connector or public commissioning integration is included.
import {validOwnerStatus} from './owner-status.mjs';
const headers={'Cache-Control':'no-store','X-Content-Type-Options':'nosniff','Referrer-Policy':'no-referrer','Content-Security-Policy':"default-src 'none'; frame-ancestors 'none'; base-uri 'none'",'Content-Type':'application/json'};
const json=(v,status=200)=>new Response(JSON.stringify(v),{status,headers});
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
async function boundedJson(req){
 const n=Number(req.headers.get('content-length'));
 if(!Number.isSafeInteger(n)||n<=0||n>512||String(n)!==req.headers.get('content-length')||req.headers.get('content-type')!=='application/json'||req.headers.has('content-encoding')||req.headers.has('transfer-encoding')||!req.body)throw Error('denied');
 const r=req.body.getReader(),a=new Uint8Array(n);let offset=0,id;
 const timeout=new Promise((_,reject)=>{id=setTimeout(()=>reject(Error('denied')),5000)});
 try{for(;;){const x=await Promise.race([r.read(),timeout]);if(x.done)break;if(!(x.value instanceof Uint8Array)||x.value.length===0||offset+x.value.length>n)throw Error('denied');a.set(x.value,offset);offset+=x.value.length}if(offset!==n||req.signal.aborted)throw Error('denied');return JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(a))}
 catch(e){void r.cancel().catch(()=>{});throw e}finally{clearTimeout(id);a.fill(0);try{r.releaseLock()}catch{}}
}
export function createProtectedWorkHandler({origin,channel,resolvePlatformPrincipal,enabled=false}){
 if(!/^https:\/\/[a-z0-9.-]+\.chatgpt\.site$/.test(origin)||typeof resolvePlatformPrincipal!=='function')throw Error('invalid protected host binding');
 const tool={name:'publish_protected_device_work_status',description:'Publish only separately approved bounded owner-approved project summaries, completed work and reports to the verified owner’s enrolled protected physical LCD. No private household or connected-app records, credentials, URLs, reminders, actions, or usage. Requires exact active owner-device hardware and scope grant.',inputSchema:{type:'object',properties:{box:{type:'string',pattern:'^[a-f0-9]{32}$'},status:{type:'object'}},required:['box','status'],additionalProperties:false}};
 return {
  async device(req){try{
   const u=new URL(req.url);
   if(!enabled||u.origin!==origin||u.search||u.pathname!=='/durable/device/read'||req.method!=='POST')return json({error:'denied'},403);
   const a=await boundedJson(req);const wire=await channel.read(a);return wire?new Response(wire,{headers}):json({state:'empty'},404)
  }catch{return json({error:'denied'},403)}},
  async mcp(req,body){const id=body?.id??null,ok=result=>({jsonrpc:'2.0',id,result}),deny=()=>({jsonrpc:'2.0',id,error:{code:-32000,message:'denied'}});
   try{const u=new URL(req.url);if(!enabled||u.origin!==origin||u.search||u.pathname!=='/mcp'||req.method!=='POST'||body?.jsonrpc!=='2.0')return deny();
    const p=await resolvePlatformPrincipal(req);if(p?.verified!==true||!hex(p.owner,64))return deny();
    if(body.method==='tools/list')return ok({tools:[tool]});
    const a=body.params?.arguments;if(body.method!=='tools/call'||body.params?.name!==tool.name||!exact(a,['box','status'])||!hex(a.box,32)||!validOwnerStatus(a.status))return deny();
    return ok({content:[{type:'text',text:JSON.stringify(await channel.publish(p,a.box,a.status))}]})
   }catch{return deny()}
  }
 }
}
