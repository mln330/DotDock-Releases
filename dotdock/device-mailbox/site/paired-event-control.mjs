// Isolated one-shot synthetic commissioning event control. Owner auth is
// established by the Site's verified principal before any MCP event method.
// Device/helper HTTP routes are job-only, scoped with a separate ephemeral
// QA helper key. No account token, status or arbitrary prompt.
import {PairingStore} from './pairing-store.mjs';
import {PairedEventCoordinator} from './paired-event-coordinator.mjs';
import {makePairedSubscription} from './paired-event-dispatch.mjs';
const enc=new TextEncoder(),hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const check=x=>{if(!x)throw Error('denied')};
const exact=(x,k)=>x&&typeof x==='object'&&!Array.isArray(x)&&Object.keys(x).sort().join(',')===k.slice().sort().join(',');
const sha=async s=>Array.from(new Uint8Array(await crypto.subtle.digest('SHA-256',enc.encode(s))),x=>x.toString(16).padStart(2,'0')).join('');
export function eventControlEnabled(env,c,now){
 return c?.mode==='synthetic'&&env.DD_PAIR_MODE==='synthetic'&&env.DD_PAIR_EVENT_MODE==='synthetic_one_request'&&hex(env.DD_PAIR_EVENT_BOX,32)&&hex(env.DD_PAIR_EVENT_WRAP,64)&&((env.DD_PAIR_EVENT_HELPER_MODE===undefined||env.DD_PAIR_EVENT_HELPER_MODE==='trusted_qa')&&hex(env.DD_PAIR_EVENT_HELPER_KEY,64)&&env.DD_PAIR_EVENT_WRAP!==env.DD_PAIR_EVENT_HELPER_KEY&&env.DD_PAIR_EVENT_HELPER_KEY!==env.DD_PAIR_WRAP||env.DD_PAIR_EVENT_HELPER_MODE==='paired_device_qa'&&env.DD_PAIR_EVENT_HELPER_KEY===undefined)&&env.DD_PAIR_EVENT_WRAP!==env.DD_PAIR_WRAP&&Number.isSafeInteger(now)&&c.expires>now&&Number.isSafeInteger(Number(env.DD_PAIR_EVENT_EXPIRES))&&Number(env.DD_PAIR_EVENT_EXPIRES)>now&&Number(env.DD_PAIR_EVENT_EXPIRES)<=Math.min(c.expires,now+120000);
}
// Discovery can be commissioned while the Site is owner-private, *before* the
// 120-second live window. This exposes only the fixed event definition; it
// cannot arm, dispatch, claim, publish or authorize any payload. It is kept
// separately gated and must be removed after commissioning.
export function eventCatalogEnabled(env,c,now){
 return eventControlEnabled(env,c,now)||(c?.mode==='synthetic'&&env.DD_PAIR_MODE==='synthetic'&&env.DD_PAIR_EVENT_CATALOG_ONLY==='synthetic_discovery'&&Number.isSafeInteger(now)&&Number.isSafeInteger(c.expires)&&c.expires>now&&c.expires-now<=3600000);
}
function coordinator(env,c,key){return new PairedEventCoordinator(env.DB,{...c,expires:Math.min(c.expires,Number(env.DD_PAIR_EVENT_EXPIRES))},env.DD_PAIR_EVENT_BOX,env.DD_PAIR_EVENT_WRAP,key);}
async function paired(env,c){const p=new PairingStore(env.DB,env.DD_PAIR_WRAP),k=await p.activeForOwner(env.DD_PAIR_EVENT_BOX,c.owner);check(k.ownerScope===c.owner);return k;}
async function helperKey(env,c){
 if(env.DD_PAIR_EVENT_HELPER_MODE!=='paired_device_qa')return env.DD_PAIR_EVENT_HELPER_KEY;
 const k=await paired(env,c),reader=await crypto.subtle.importKey('raw',bytes(k.reader),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 const raw=new Uint8Array(await crypto.subtle.sign('HMAC',reader,enc.encode('dotdock/paired-event-helper/v1')));
 return Array.from(raw,x=>x.toString(16).padStart(2,'0')).join('');
}
export const pairedEventDefinition={name:'dotdock.request_ready',description:'One fixed public synthetic paired hardware commissioning request. Claim the exact box/request ID once; never access private data, invoke actions or treat a fixture as user voice.',delivery:['webhook'],inputSchema:{type:'object',properties:{},additionalProperties:false},payloadSchema:{type:'object',properties:{request_id:{type:'string'},box:{type:'string'}},required:['request_id','box'],additionalProperties:false}};
export async function ownerEventControl(env,c,owner,method,p,clock=Date.now,sleep=ms=>new Promise(r=>setTimeout(r,ms))){
 const now=clock();check(eventCatalogEnabled(env,c,now)&&owner===c.owner);
 // Catalog is owner-only, no side effects and no account data.
 if(method==='events/list'){check(exact(p??{},[]));return {events:[pairedEventDefinition]};}
 check(eventControlEnabled(env,c,now));
 const ctrl=coordinator(env,c,method==='events/unsubscribe'?'':await helperKey(env,c));
 if(method==='events/unsubscribe'){
  check(p?.name==='dotdock.request_ready'&&exact(p.arguments??{},[])&&exact(p.delivery,['mode','url'])&&p.delivery.mode==='webhook');
  const s=await ctrl.row('paired_event_subscription');if(!s)return {};
  // Subscription ID is bound to exact owner, box and canonical callback URL.
  const fake='whsec_'+btoa(String.fromCharCode(...new Uint8Array(32)));
  const sub=await makePairedSubscription(c,env.DD_PAIR_EVENT_BOX,{name:p.name,arguments:{},delivery:{...p.delivery,secret:fake}},now);check(sub.subscription===s.subscription_id);await ctrl.revoke();return {};
 }
 check(method==='events/subscribe');await paired(env,c);
 const r=await ctrl.reserve(p,now);
 try{
  // Provider subscribe waits only for the exact independently authenticated
  // QA helper's signed TLS receipt; no fabricated client echo.
  while(clock()<r.expires){
   const s=await ctrl.row('paired_event_subscription');
   if(s?.state==='armed'&&s.subscription_id===r.subscription){await paired(env,c);return {id:r.subscription,refreshBefore:new Date(Math.min(c.expires,Number(env.DD_PAIR_EVENT_EXPIRES))).toISOString(),cursor:null,truncated:false};}
   if(s?.state!=='verifying')break;
   await sleep(100);
  }
  throw Error('denied');
 }catch(e){await ctrl.revoke();throw e;}
}
export async function helperEventControl(env,c,path,a,now){
 check(eventControlEnabled(env,c,now)&&['/device/event/pull','/device/event/receipt'].includes(path));
 const op=path.endsWith('/pull')?'pull':'receipt';
 check(exact(a,op==='pull'?['box','ts','nonce','proof']:['box','ts','nonce','proof','receipt'])&&a.box===env.DD_PAIR_EVENT_BOX&&Number.isSafeInteger(a.ts)&&Math.abs(now-a.ts)<=5000&&hex(a.nonce,32)&&hex(a.proof,64));
 let suffix='';
 if(op==='receipt'){check(exact(a.receipt,['raw','tag'])&&typeof a.receipt.raw==='string'&&a.receipt.raw.length<=4096&&hex(a.receipt.tag,64));suffix='\n'+await sha(JSON.stringify([a.receipt.raw,a.receipt.tag]));}
 const hk=await helperKey(env,c);const key=await crypto.subtle.importKey('raw',bytes(hk),{name:'HMAC',hash:'SHA-256'},false,['verify']);
 check(await crypto.subtle.verify('HMAC',key,bytes(a.proof),enc.encode('dd-paired-helper-v1\n'+op+'\n'+a.box+'\n'+a.ts+'\n'+a.nonce+suffix)));
 await paired(env,c);
 await env.DB.prepare('DELETE FROM nonce WHERE box=? AND expires<=?').bind(a.box,now).run();
 const n=await env.DB.prepare("INSERT OR IGNORE INTO nonce(box,nonce,expires) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM nonce WHERE box=?)<64 AND EXISTS(SELECT 1 FROM pairing WHERE pair_id=? AND owner_scope=? AND phase='active')").bind(a.box,a.nonce,now+10000,a.box,a.box,c.owner).run();check(n.meta.changes===1);
 const ctrl=coordinator(env,c,hk);
 if(op==='receipt')return ctrl.finish(a.receipt,now);
 const j=await ctrl.row('paired_event_job'),o=await ctrl.row('paired_event_outbox');
 if(j?.state==='done'&&j.kind==='verification'&&o?.state==='pending')await ctrl.prepareEvent(now);
 const ready=await ctrl.row('paired_event_job');
 if(!ready||ready.state!=='queued'||ready.expires<=now)return {state:'empty'};
 return {state:'leased',scope:c.scope,job:await ctrl.lease(now)};
}
export async function revokePairedEvent(env,c,box){if(c?.mode==='synthetic'&&env.DD_PAIR_EVENT_MODE==='synthetic_one_request'&&hex(env.DD_PAIR_EVENT_BOX,32)&&box===env.DD_PAIR_EVENT_BOX)await coordinator(env,c,'').revoke();}
