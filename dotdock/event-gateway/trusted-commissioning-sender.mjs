// Owner-managed, outbound-only transport primitive. No listener, deployment,
// account credential, or model invocation. Caller independently configures
// exact owner binding, trusted callback host and ephemeral 32-byte pairing key.
import {resolve4,resolve6} from 'node:dns/promises';
import {request as https} from 'node:https';
import {createHmac,timingSafeEqual} from 'node:crypto';
import {isIP} from 'node:net';
import {publicV4,callbackURL} from './node-callback-offline.mjs';
const rid=/^[a-f0-9]{32}$/, ownerId=/^[a-f0-9]{64}$/;
const exact=(obj,keys)=>obj && typeof obj==='object' && !Array.isArray(obj) && Object.keys(obj).length===keys.length && keys.every(k=>Object.hasOwn(obj,k));
const fail=(p,msg)=>{if(!p)throw Error(msg)};
const b64=/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/;
function decode(s,max){fail(typeof s==='string'&&s.length<=4*Math.ceil(max/3)&&b64.test(s),'bad_b64');const b=Buffer.from(s,'base64');fail(b.length<=max&&b.toString('base64')===s,'bad_b64');return b}
function tag(key,domain,value){return createHmac('sha256',key).update(domain+'\0'+JSON.stringify(value)).digest('hex')}
function validTag(key,domain,value,t){return typeof t==='string'&&ownerId.test(t)&&timingSafeEqual(Buffer.from(t,'hex'),Buffer.from(tag(key,domain,value),'hex'))}
async function deadline(p,ms){fail(ms>0,'expired');let t;return Promise.race([p,new Promise((_,r)=>{t=setTimeout(()=>r(Error('timeout')),ms)})]).finally(()=>clearTimeout(t))}
// Conservative public IPv6 classification for complete DNS set validation only.
// We never dial IPv6; the validated IPv4 pin remains the only socket target.
// Primary references: IANA IPv6 Special-Purpose registry and global-unicast
// allocation registry; OpenAI MCP Events Go callback transport sample.
export function publicV6(ip){
 if(typeof ip!=='string'||ip.includes('%')||ip.includes('.')||isIP(ip)!==6)return false;
 const halves=ip.split('::');
 if(halves.length>2)return false;
 const left=halves[0]?halves[0].split(':'):[];
 const right=halves.length===2&&halves[1]?halves[1].split(':'):[];
 const missing=8-left.length-right.length;
 if(halves.length===1&&missing!==0||halves.length===2&&missing<1)return false;
 const words=[...left,...Array(halves.length===2?missing:0).fill('0'),...right];
 if(words.length!==8||words.some(w=>!/^[0-9a-fA-F]{1,4}$/.test(w)))return false;
 const a=parseInt(words[0],16),b=parseInt(words[1],16);
 if((a&0xe000)!==0x2000)return false; // global-unicast 2000::/3 only
 if(a===0x2001&&((b&0xfe00)===0||b===0x0db8))return false; // protocol assignments, documentation
 if(a===0x2002||a===0x3ffe)return false; // 6to4, withdrawn 6bone
 if(a===0x3fff&&(b&0xf000)===0)return false; // 3fff::/20 documentation
 return true;
}
export async function completePublicV4(host,{a=resolve4,aaaa=resolve6,timeoutMs=2000}={}){
 // OS lookup(all:true) may select one family or suppress empty/failure. Query explicitly.
 // ENODATA is the only accepted negative on either family; every A and AAAA
 // address must pass classification. ENOTFOUND/SERVFAIL/timeout fail.
 async function query(fn){try{const r=await fn(host);fail(Array.isArray(r)&&r.length<=8,'dns');return r}catch(e){if(e.code==='ENODATA')return [];throw Error('dns')}}
 const [v4,v6]=await deadline(Promise.all([query(a),query(aaaa)]),timeoutMs);
 fail(v4.length>0&&v4.every(publicV4)&&v6.every(publicV6),'nonpublic_or_unsupported_dns');return v4;
}
export function pinnedSignedPost(u,body,headers,pin,budgetMs,{request=https,stage=()=>{}}={}){
 fail(isIP(pin)===4&&publicV4(pin)&&budgetMs>0&&budgetMs<=10000,'invalid_pin');
 return new Promise((resolve,reject)=>{
  let done=false,req,timer;const finish=(err,res)=>{if(done)return;done=true;clearTimeout(timer);if(err){req?.destroy();reject(Error(err))}else resolve(res)};
  timer=setTimeout(()=>finish('timeout'),budgetMs);
  const opts={protocol:'https:',hostname:u.hostname,servername:u.hostname,port:443,path:u.pathname+u.search,method:'POST',agent:false,family:4,autoSelectFamily:false,rejectUnauthorized:true,headers,
    lookup(h,o,cb){if(h!==u.hostname)return cb(Error('host_changed'));return o?.all?cb(null,[{address:pin,family:4}]):cb(null,pin,4)}};
  try{
   req=request(opts,res=>{
    const status=res.statusCode??0,type=res.headers['content-type']??'';
    if(Number.isInteger(status)&&status>=100&&status<=599)stage('callback_response',status);
    if(status<200||status>=300||typeof type!=='string'||type.length>128||res.headers.location||res.headers['content-encoding']){res.destroy();finish('invalid_response');return}
    let n=0;const parts=[];res.on('data',b=>{n+=b.length;if(n>2048){res.destroy();finish('oversize_response')}else parts.push(b)});
    res.on('error',()=>finish('response_error'));res.on('aborted',()=>finish('response_error'));
    res.on('end',()=>finish(null,{status,contentType:type,bodyB64:Buffer.concat(parts).toString('base64')}));
   });
   req.on('error',()=>finish('request_error'));
   req.on('socket',socket=>socket.once('secureConnect',()=>{
    // No application bytes until the peer is authenticated and matches the pinned address.
    if(done)return;
    if(socket.authorized!==true||socket.remoteAddress!==pin){finish('peer_mismatch');return}
    stage('callback_tls');req.end(body);
   }));
  }catch{finish('request_error')}
 });
}
const JOB_KEYS=['version','owner','scope','id','nonce','expires','url','headers','bodyB64'];
const H_KEYS=['Content-Type','Content-Length','webhook-id','webhook-timestamp','webhook-signature','X-MCP-Subscription-Id'];
// Preserve the Worker signing contract across intermediary JSON key ordering.
// Only known headers are normalized; duplicate/case collisions are rejected.
function canonicalJob(j){
 fail(exact(j,JOB_KEYS),'job_schema');
 const headers=j.headers;fail(headers&&typeof headers==='object'&&!Array.isArray(headers),'headers');
 const names=Object.keys(headers), lower=new Map();
 for(const n of names){const l=n.toLowerCase();fail(!lower.has(l),'headers');lower.set(l,headers[n]);}
 fail(names.length===H_KEYS.length&&H_KEYS.every(n=>lower.has(n.toLowerCase())),'headers');
 const ordered={};for(const n of H_KEYS)ordered[n]=lower.get(n.toLowerCase());
 return Object.fromEntries(JOB_KEYS.map(n=>[n,n==='headers'?ordered:j[n]]));
}
export function sealJob(key,j){const canonical=canonicalJob(j);return {...canonical,tag:tag(key,'dd-job-v1',canonical)}}

export function verifyReceipt(key,receipt,job,now=Date.now()){
 try {
  const {tag:t,...r}=receipt;
  fail(exact(r,['version','owner','scope','id','nonce','expires','status','contentType','bodyB64'])&&validTag(key,'dd-receipt-v1',r,t),'tag');
  fail(r.version===1&&r.owner===job.owner&&r.scope===job.scope&&r.id===job.id&&r.nonce===job.nonce&&r.expires===job.expires&&now<r.expires,'binding');
  fail(Number.isInteger(r.status)&&r.status>=200&&r.status<300&&typeof r.contentType==='string'&&r.contentType.length<=128,'receipt');
  return {...r,body:decode(r.bodyB64,2048)};
 } catch{return null}
}
export function makeTrustedSender({key,owner,scope,allowedHosts,resolve=completePublicV4,post=pinnedSignedPost,now=Date.now,stage=()=>{},mono=()=>performance.now()}){
 fail(Buffer.isBuffer(key)&&key.length===32&&ownerId.test(owner)&&rid.test(scope)&&allowedHosts instanceof Set&&allowedHosts.size===1,'config');
 const used=new Map();
 return async function send(job,lease=null){
  fail(job&&typeof job==='object','job');const {tag:t,...raw}=job,j=canonicalJob(raw);
  fail(validTag(key,'dd-job-v1',j,t),'auth');
  const start=now(),monoStart=mono(),serverAt=lease?.serverAt??start;
  // For authenticated Site claims, localDeadline uses elapsed monotonic time
  // since the request started before the server claim. Local wall-clock skew
  // cannot extend the signed server lease; direct registry mode stays strict.
  const budget=lease?lease.deadlineMono-monoStart:j.expires-start;
  const remaining=()=>Math.floor(budget-(mono()-monoStart));
  const fresh=()=>remaining()>0&&(!lease?now()>=start&&now()<j.expires:true);
  fail(j.version===1&&j.owner===owner&&j.scope===scope&&rid.test(j.id)&&rid.test(j.nonce)&&Number.isSafeInteger(j.expires)&&Number.isSafeInteger(serverAt)&&fresh()&&budget<=10000&&j.expires>serverAt&&j.expires-serverAt<=10000,'binding');
  for(const [n,e] of used)if(e<=start)used.delete(n);fail(used.size<32&&!used.has(j.nonce),'replay_or_capacity');
  const u=callbackURL(j.url,allowedHosts),body=decode(j.bodyB64,2048),h=j.headers;
  fail(exact(h,H_KEYS)&&h['Content-Type']==='application/json'&&h['Content-Length']===String(body.length)&&/^\d{10}$/.test(h['webhook-timestamp'])&&Math.abs(serverAt/1000-Number(h['webhook-timestamp']))<=30&&/^v1,[A-Za-z0-9+/]{43}=$/.test(h['webhook-signature'])&&/^sub_[a-f0-9]{64}$/.test(h['X-MCP-Subscription-Id']),'headers');
  const v=JSON.parse(body.toString('utf8'));
  fail((exact(v,['type','challenge'])&&v.type==='verification'&&/^[a-f0-9]{48}$/.test(v.challenge)&&/^msg_verification_[a-f0-9]{32}$/.test(h['webhook-id']))||
       (exact(v,['eventId','name','timestamp','data','cursor'])&&v.eventId===h['webhook-id']&&/^evt_[a-f0-9]{32}$/.test(v.eventId)&&v.name==='dotdock.request_ready'&&typeof v.timestamp==='string'&&v.timestamp.length<=32&&v.cursor===null&&exact(v.data,['request_id'])&&rid.test(v.data.request_id)),'event');
  used.set(j.nonce,start+10000);
  const answers=await resolve(u.hostname,{timeoutMs:Math.min(2000,remaining())});
  fail(fresh()&&Array.isArray(answers)&&answers.length>0&&answers.length<=8&&answers.every(publicV4),'dns');
  stage('callback_dns');const r=await post(u,body,h,answers[0],remaining(),{stage});
  fail(fresh()&&exact(r,['status','contentType','bodyB64'])&&r.status>=200&&r.status<300&&typeof r.contentType==='string'&&r.contentType.length<=128,'response');
  decode(r.bodyB64,2048);
  const out={version:1,owner,scope,id:j.id,nonce:j.nonce,expires:j.expires,...r};
  return {...out,tag:tag(key,'dd-receipt-v1',out)};
 };
}
// Adapt the existing registry's send(sub,wire,checkActive,expires) seam.
// dispatch must be an independently authenticated owner-bound local helper
// delivery, NOT a browser/replay proxy or a trust-on-first-use device.
export function makeRegistryRelay({key,owner,scope,allowedHosts,dispatch,randomId,now=Date.now}){
 fail(Buffer.isBuffer(key)&&key.length===32&&ownerId.test(owner)&&rid.test(scope)&&allowedHosts instanceof Set&&allowedHosts.size===1&&typeof dispatch==='function'&&typeof randomId==='function','config');
 return async function relay(sub,wire,checkActive,expires){
  const start=now(),end=Math.min(expires,start+10000);
  fail(Number.isSafeInteger(end)&&end>start&&await checkActive(),'inactive');
  const u=callbackURL(sub.url,allowedHosts);fail(Buffer.isBuffer(wire.body)&&wire.body.length<=2048,'body');
  const id=randomId(),nonce=randomId();fail(rid.test(id)&&rid.test(nonce)&&id!==nonce,'nonce');
  const j={version:1,owner,scope,id,nonce,expires:end,url:u.href,headers:wire.headers,bodyB64:wire.body.toString('base64')};
  const raw=await deadline(dispatch(sealJob(key,j)),end-now());
  const r=verifyReceipt(key,raw,j,now());
  fail(r&&await checkActive()&&now()<end,'unverified_receipt');
  return {status:r.status,contentType:r.contentType,body:r.body};
 };
}

// Bounded polling loop for an *already authenticated* owner-only Site HTTP
// binding. Never supply a Site-wide bearer, account token or forge trusted
// identity. The caller must establish scoped helper access independently.
export async function pollTrustedHelper({key,owner,scope,siteOrigin,authFetch,send,randomId,expires,now=Date.now,sleep=ms=>new Promise(r=>setTimeout(r,ms)),stage=()=>{},mono=()=>performance.now(),oneRequest=false,qa=false,renderQA=null}){
 fail(Buffer.isBuffer(key)&&key.length===32&&ownerId.test(owner)&&rid.test(scope)&&typeof authFetch==='function'&&typeof send==='function'&&typeof randomId==='function'&&(!qa||oneRequest&&typeof renderQA==='function'),'config');
 const origin=new URL(siteOrigin);fail(origin.protocol==='https:'&&!origin.username&&!origin.password&&!origin.hash&&!origin.search&&origin.pathname==='/'&&origin.origin===siteOrigin&&Number.isSafeInteger(expires)&&expires>now()&&expires-now()<=(oneRequest?120000:60000),'origin_or_expiry');
 async function api(op,path,extra={}){
  const sentMono=mono(),nonce=randomId();fail(rid.test(nonce)&&now()<expires,'expired');
  const v={owner,scope,op,time:now(),nonce,...extra};
  const r=await deadline(authFetch(new URL(path,origin),{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({...v,proof:tag(key,'dd-helper-api-v1',v)}),redirect:'error',cache:'no-store'}),Math.min(1500,expires-now()));
  fail(r?.ok&&r.headers?.get('content-type')?.split(';')[0]==='application/json'&&now()<expires,'site_auth_or_response');
  // Bounded body, do not parse arbitrary provider HTML.
  let length=0,parts=[];const reader=r.body.getReader();
  try{while(true){const x=await deadline(reader.read(),Math.min(1500,expires-now()));if(x.done)break;length+=x.value.byteLength;fail(length<=8192,'oversize');parts.push(Buffer.from(x.value))}}finally{await reader.cancel().catch(()=>{})}
  return {value:JSON.parse(Buffer.concat(parts).toString('utf8')),nonce,sentMono};
 }
 let verified=false,qaId=null;for(let attempt=0;attempt<240&&now()<expires;attempt++){
  if(qa&&verified&&!qaId){const {value:q}=await api('qa_submit','/api/commission/qa-submit');if(q.state==='awaiting_activation'){await sleep(850);continue;}fail(q.state==='submitted'&&q.qa_synthetic===true&&rid.test(q.request_id)&&Number.isSafeInteger(q.expires_ms)&&q.expires_ms>now(),'qa_state');qaId=q.request_id;stage('qa_submitted');}
  const {value:pulled,nonce,sentMono}=await api('pull','/api/commission/pull');stage('pull_authenticated');
  if(pulled.state==='empty'){await sleep(850);continue}
  fail(exact(pulled,['state','job','claim'])&&pulled.state==='claimed','invalid_job_state');
  const {tag:t,...raw}=pulled.claim??{},j=pulled.job;
  const claimKeys=['owner','scope','id','nonce','pull_nonce','expires','server_at'];
  fail(exact(raw,claimKeys),'claim_auth');
  const c=Object.fromEntries(claimKeys.map(k=>[k,raw[k]]));
  fail(validTag(key,'dd-claim-v1',c,t)&&c.owner===owner&&c.scope===scope&&c.id===j?.id&&c.nonce===j?.nonce&&c.expires===j?.expires&&c.pull_nonce===nonce&&Number.isSafeInteger(c.server_at)&&Number.isSafeInteger(c.expires)&&c.expires>c.server_at&&c.expires-c.server_at<=10000,'claim_auth');
  const deadlineMono=sentMono+Math.min(10000,c.expires-c.server_at);
  fail(mono()<deadlineMono,'expired');
  stage('job_claimed');
  const body=JSON.parse(decode(j.bodyB64,2048).toString('utf8')),kind=body.type==='verification'?'verification':body.name==='dotdock.request_ready'?'event':'invalid';
  fail(oneRequest?(verified?kind==='event':kind==='verification'):kind==='verification','unexpected_job_kind');
  if(qa&&kind==='event')fail(body.data?.request_id===qaId,'qa_state');
  if(oneRequest&&kind==='event'){const {value:checked}=await api('check','/api/commission/check',{job_id:j.id,job_nonce:j.nonce});fail(checked.state==='active'&&mono()<deadlineMono,'inactive');}
  const receipt=await send(j,{serverAt:c.server_at,deadlineMono});stage('receipt_signed');
  const {value:settled}=await api('receipt','/api/commission/receipt',{receipt});fail(settled.state==='completed','receipt_unsettled');stage('receipt_accepted');if(oneRequest&&!verified){verified=true;stage('verification_complete');continue;}if(oneRequest)stage('event_complete');
  if(qa){for(let i=0;i<240&&now()<expires;i++){const {value:q}=await api('qa_state','/api/commission/qa-state',{request_id:qaId});fail(q.qa_synthetic===true&&q.request_id===qaId&&Number.isSafeInteger(q.expires_ms)&&now()<q.expires_ms,'qa_state');if(q.state==='pending'||q.state==='claimed'){await sleep(850);continue;}fail(q.state==='ready'&&ownerId.test(q.view_digest)&&q.view&&typeof q.view==='object','qa_state');const receipt=await renderQA(q.view,q.expires_ms,{requestId:qaId,viewDigest:q.view_digest});fail(receipt===true&&now()<q.expires_ms,'qa_render');stage('qa_rendered');const {value:ack}=await api('qa_ack','/api/commission/qa-ack',{request_id:qaId,view_digest:q.view_digest});fail(ack.state==='acknowledged'&&ack.request_id===qaId&&ack.qa_synthetic===true,'qa_state');stage('qa_acknowledged');return {state:'qa_completed'};}throw Error('expired');}
  return {state:'completed'};
 }
 return {state:'expired'};
}
