// Worker-compatible owner-only one-job commissioning transport. Source only.
// Requires existing trusted Sites owner header AND an ephemeral key proof.
const ddCE=new TextEncoder(),ddCD=new TextDecoder(),ddCHex=b=>Array.from(b,x=>x.toString(16).padStart(2,'0')).join('');
const ddCBytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const ddCID=s=>typeof s==='string'&&/^[a-f0-9]{32}$/.test(s);
const ddCOwner=s=>typeof s==='string'&&/^[a-f0-9]{64}$/.test(s);
const ddCExact=(v,k)=>v&&typeof v==='object'&&!Array.isArray(v)&&Object.keys(v).length===k.length&&k.every(x=>Object.hasOwn(v,x));
const ddCFail=(v,m)=>{if(!v)throw Error(m)};
const ddCRandom=()=>ddCHex(crypto.getRandomValues(new Uint8Array(16)));
const ddCTag=async(c,domain,v)=>ddCHex(new Uint8Array(await crypto.subtle.sign('HMAC',await crypto.subtle.importKey('raw',ddCBytes(c.key),{name:'HMAC',hash:'SHA-256'},false,['sign']),ddCE.encode(domain+'\0'+JSON.stringify(v)))));
const ddCCheck=async(c,domain,v,t)=>typeof t==='string'&&ddCOwner(t)&&await crypto.subtle.verify('HMAC',await crypto.subtle.importKey('raw',ddCBytes(c.key),{name:'HMAC',hash:'SHA-256'},false,['verify']),ddCBytes(t),ddCE.encode(domain+'\0'+JSON.stringify(v)));
function ddCConfig(env,now=Date.now()){
 const e=Number(env.DD_COMMISSION_EXPIRES_MS),host=env.DD_COMMISSION_CALLBACK_HOST,origin=env.STATUS_ORIGIN;
 if(env.DD_COMMISSION_MODE!=='enabled'||env.DD_COMMISSION_VERIFY_ONLY!=='enabled'||env.PRIVATE_OWNER_GATE_ATTESTED!=='true'||env.DD_COMMISSION_SERVICE_ACCESS!=='enabled'||!ddCID(env.DD_COMMISSION_ID)||!ddCID(env.DD_COMMISSION_SCOPE)||env.DD_COMMISSION_SCOPE!==env.STATUS_SCOPE||!ddCOwner(env.DD_COMMISSION_OWNER_HASH)||env.DD_COMMISSION_OWNER_HASH!==env.STATUS_OWNER_HASH||!ddCOwner(env.DD_COMMISSION_KEY_HEX)||env.STATUS_MODE!=='enabled'||!Number.isSafeInteger(e)||e<=now||e-now>120000||host!=='connectors.api.openai.com')return null;
 try{const u=new URL(origin);if(u.protocol!=='https:'||u.origin!==origin)return null;}catch{return null}
 return {id:env.DD_COMMISSION_ID,scope:env.DD_COMMISSION_SCOPE,owner:env.DD_COMMISSION_OWNER_HASH,key:env.DD_COMMISSION_KEY_HEX,end:e,host,origin}
}
// Diagnostic only: authenticated owner subscribe, enumerated stage/reason,
// timestamp, configured commission ID. No payload/URL/secret/identity stored.
const ddCStages=new Set(['entered','config_rejected','args_start','args_valid','attempt_reserved','job_queued','job_claimed','receipt_accepted','verified','error']);
const ddCReasons=new Set(['none','discovery_disabled','mode','gate','service','id','scope','owner','key','status','expiry','host','origin','unauthorized','params','expired','already_attempted','secret','signature','job','busy','gone','timeout','challenge_response','challenge','other']);
function ddCConfigReason(env,now=Date.now()){
 if(env.DD_COMMISSION_MODE!=='enabled'||env.DD_COMMISSION_VERIFY_ONLY!=='enabled')return 'mode';
 if(env.PRIVATE_OWNER_GATE_ATTESTED!=='true')return 'gate';
 if(env.DD_COMMISSION_SERVICE_ACCESS!=='enabled')return 'service';
 if(!ddCID(env.DD_COMMISSION_ID))return 'id';
 if(!ddCID(env.DD_COMMISSION_SCOPE)||env.DD_COMMISSION_SCOPE!==env.STATUS_SCOPE)return 'scope';
 if(!ddCOwner(env.DD_COMMISSION_OWNER_HASH)||env.DD_COMMISSION_OWNER_HASH!==env.STATUS_OWNER_HASH)return 'owner';
 if(!ddCOwner(env.DD_COMMISSION_KEY_HEX))return 'key';
 if(env.STATUS_MODE!=='enabled')return 'status';
 const e=Number(env.DD_COMMISSION_EXPIRES_MS);if(!Number.isSafeInteger(e)||e<=now||e-now>120000)return 'expiry';
 if(env.DD_COMMISSION_CALLBACK_HOST!=='connectors.api.openai.com')return 'host';
 try{const u=new URL(env.STATUS_ORIGIN);if(u.protocol!=='https:'||u.origin!==env.STATUS_ORIGIN)return 'origin';}catch{return 'origin'}
 return 'other';
}
async function ddCDiag(env,stage,reason='none'){
 // Only called after actual statusMcp owner authentication. Invalid config id
 // is never retained. At most one first observation per stage per attempt.
 if(env.DD_COMMISSION_VERIFY_ONLY!=='enabled'||!ddCID(env.DD_COMMISSION_ID)||!ddCStages.has(stage))return;
 if(!ddCReasons.has(reason))reason='other';
 try{await env.DB.prepare('INSERT OR IGNORE INTO dd_commission_diagnostics(commission_id,stage,observed_ms,reason) VALUES(?,?,?,?)').bind(env.DD_COMMISSION_ID,stage,Date.now(),reason).run()}catch{}
}
async function ddCSeal(c,kind,id,nonce,expiry,v){
 const material=await crypto.subtle.digest('SHA-256',ddCE.encode('dd-commission-storage-v1\0'+c.key));
 const k=await crypto.subtle.importKey('raw',material,'AES-GCM',false,['encrypt']);const iv=crypto.getRandomValues(new Uint8Array(12));
 const aad=ddCE.encode(JSON.stringify([kind,c.scope,c.owner,id,nonce,expiry]));
 const ct=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad},k,ddCE.encode(JSON.stringify(v))));
 return {iv:ddCHex(iv),ct:ddCHex(ct)}
}
async function ddCOpen(c,kind,r,domain=kind){
 const material=await crypto.subtle.digest('SHA-256',ddCE.encode('dd-commission-storage-v1\0'+c.key));
 const k=await crypto.subtle.importKey('raw',material,'AES-GCM',false,['decrypt']),aid=ddCE.encode(JSON.stringify([domain,c.scope,c.owner,r.job_id,r.nonce,r.expires_ms]));
 const iv=kind==='job'?r.iv:r.receipt_iv,ct=kind==='job'?r.ciphertext:r.receipt_ciphertext;
 return JSON.parse(ddCD.decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:ddCBytes(iv),additionalData:aid},k,ddCBytes(ct))))
}
const ddCPurge=async(env,c,now)=>{await env.DB.prepare('DELETE FROM dd_commission_jobs WHERE scope=? AND expires_ms<=?').bind(c.scope,now).run();await env.DB.prepare('DELETE FROM dd_commission_replays WHERE scope=? AND expires_ms<=?').bind(c.scope,now).run()};
async function ddCProof(env,c,a,op,now){
 const {proof,...v}=a;
 ddCFail(ddCID(v.nonce)&&Number.isSafeInteger(v.time)&&Math.abs(v.time-now)<=5000&&v.owner===c.owner&&v.scope===c.scope&&v.op===op&&await ddCCheck(c,'dd-helper-api-v1',v,proof),'auth');
 const row=await env.DB.prepare('INSERT OR IGNORE INTO dd_commission_replays(scope,nonce,expires_ms) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM dd_commission_replays WHERE scope=?)<256').bind(c.scope,v.nonce,c.end,c.scope).run();ddCFail(row.meta.changes===1,'replay');
}
// Call only from authenticated event subscription/dispatch handler, never from a public route.
async function ddCDispatch(env,c,job,now=Date.now()){
 const {tag,...j}=job;ddCFail(job&&j.version===1&&j.owner===c.owner&&j.scope===c.scope&&ddCID(j.id)&&ddCID(j.nonce)&&Number.isSafeInteger(j.expires)&&j.expires>now&&j.expires<=Math.min(c.end,now+10000)&&await ddCCheck(c,'dd-job-v1',j,tag),'job');
 const u=new URL(j.url);ddCFail(u.protocol==='https:'&&u.hostname===c.host&&(!u.port||u.port==='443')&&!u.username&&!u.password&&!u.hash,'host');
 await ddCPurge(env,c,now);const data=await ddCSeal(c,'job',j.id,j.nonce,j.expires,job);
 const put=await env.DB.prepare("INSERT OR IGNORE INTO dd_commission_jobs(scope,owner_hash,job_id,nonce,expires_ms,state,iv,ciphertext) VALUES(?,?,?,?,?,'queued',?,?)").bind(c.scope,c.owner,j.id,j.nonce,j.expires,data.iv,data.ct).run();ddCFail(put.meta.changes===1,'busy');await ddCDiag(env,'job_queued');
 try{
  while(Date.now()<j.expires){
   const r=await env.DB.prepare("SELECT * FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND job_id=? AND nonce=?").bind(c.scope,c.owner,j.id,j.nonce).first();
   ddCFail(r,'gone');if(r.state==='completed'){const receipt=await ddCOpen(c,'receipt',r);return receipt;}
   await new Promise(r=>setTimeout(r,100))
  }throw Error('timeout')
 }finally{await env.DB.prepare('DELETE FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND job_id=? AND nonce=?').bind(c.scope,c.owner,j.id,j.nonce).run()}
}
// Pure route operation; caller must establish actual trusted owner principal before invoking.
async function ddCOperate(env,c,a,op,now=Date.now()){
 const keys=op==='pull'?['owner','scope','op','time','nonce','proof']:op==='check'?['owner','scope','op','time','nonce','proof','job_id','job_nonce']:op==='qa_submit'?['owner','scope','op','time','nonce','proof']:op==='qa_state'?['owner','scope','op','time','nonce','proof','request_id']:op==='qa_ack'?['owner','scope','op','time','nonce','proof','request_id','view_digest']:['owner','scope','op','time','nonce','proof','receipt'];
 ddCFail(ddCExact(a,keys),'schema');await ddCPurge(env,c,now);await ddCProof(env,c,a,op,now);
 const ac=env.DD_ACTIVATION_MODE==='one_request'?ddAConfig(env,now):null;if(op==='qa_submit')return ddAQASubmit(env,ac,now);if(op==='qa_state')return ddAQAState(env,ac,a,now);if(op==='qa_ack')return ddAQAAck(env,ac,a,now);if(op==='pull'&&ac)await ddAQueueEvent(env,ac,now);
 const r=await env.DB.prepare('SELECT * FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND expires_ms>?').bind(c.scope,c.owner,now).first();
 if(op==='check'){
  const event=ac?await ddAEventJob(env,ac,r):null;
  ddCFail(event&&r?.state==='claimed'&&r.job_id===a.job_id&&r.nonce===a.job_nonce&&await ddAEventValid(env,ac,event,now,true),'inactive');return {state:'active'};
 }
 if(op==='pull'){
   if(!r||r.state!=='queued')return {state:'empty'};
   const event=ac?await ddAEventJob(env,ac,r):null;if(event&&!await ddAEventValid(env,ac,event,now,true)){await ddAFinish(env,ac,event,false);return {state:'empty'}};
   const claim=await env.DB.prepare("UPDATE dd_commission_jobs SET state='claimed' WHERE scope=? AND owner_hash=? AND job_id=? AND nonce=? AND expires_ms>? AND state='queued'").bind(c.scope,c.owner,r.job_id,r.nonce,now).run();
   if(claim.meta.changes!==1)return {state:'empty'};const job=await ddCOpen(c,'job',r);await ddCDiag(env,'job_claimed');const serverAt=Date.now();ddCFail(serverAt<r.expires_ms,'expired');const ticket={owner:c.owner,scope:c.scope,id:r.job_id,nonce:r.nonce,pull_nonce:a.nonce,expires:r.expires_ms,server_at:serverAt};return {state:'claimed',job,claim:{...ticket,tag:await ddCTag(c,'dd-claim-v1',ticket)}};
 }
 ddCFail(r&&r.state==='claimed','not_claimed');const {tag,...receipt}=a.receipt??{};
 ddCFail(ddCExact(receipt,['version','owner','scope','id','nonce','expires','status','contentType','bodyB64'])&&receipt.version===1&&receipt.owner===c.owner&&receipt.scope===c.scope&&receipt.id===r.job_id&&receipt.nonce===r.nonce&&receipt.expires===r.expires_ms&&receipt.expires>now&&Number.isInteger(receipt.status)&&receipt.status>=200&&receipt.status<300&&typeof receipt.bodyB64==='string'&&receipt.bodyB64.length<=2732&&typeof receipt.contentType==='string'&&receipt.contentType.length<=128&&await ddCCheck(c,'dd-receipt-v1',receipt,tag),'receipt');
 const event=ac?await ddAEventJob(env,ac,r):null;if(event){await ddAFinish(env,ac,event,await ddAEventValid(env,ac,event));return {state:'completed'}};
 const data=await ddCSeal(c,'receipt',r.job_id,r.nonce,r.expires_ms,a.receipt);
 const out=await env.DB.prepare("UPDATE dd_commission_jobs SET state='completed',receipt_iv=?,receipt_ciphertext=? WHERE scope=? AND owner_hash=? AND job_id=? AND nonce=? AND expires_ms>? AND state='claimed'").bind(data.iv,data.ct,c.scope,c.owner,r.job_id,r.nonce,now).run();ddCFail(out.meta.changes===1,'race');await ddCDiag(env,'receipt_accepted');return {state:'completed'};
}
async function ddCRoute(req,env){
 const u=new URL(req.url);if(!['/api/commission/pull','/api/commission/receipt','/api/commission/check','/api/commission/qa-submit','/api/commission/qa-state','/api/commission/qa-ack'].includes(u.pathname))return null;
 const response=(v,s=200)=>Response.json(v,{status:s,headers:{'cache-control':'no-store','x-dd-commission-origin':'worker-v1'}});
 const c=ddCConfig(env);if(!c||req.method!=='POST'||u.search||req.headers.get('content-type')?.split(';')[0]!=='application/json'||req.headers.get('sec-fetch-site'))return response({error:'disabled'},403);
 if(u.origin!==c.origin||req.headers.has('origin')||browser(req))return response({error:'denied'},403);
 // Owner-private service access: authenticated Dispatch consumes SIWC bearer;
 // no visitor header or consent is supplied. Never synthesize an identity.
 // Missing visitor is accepted only under explicit private gate + pairing proof
 // above; actual owner-private ACL must be checked before enabling/while active.
 const p=req.headers.get('oai-authenticated-user-id');
 if(p!==null&&(!p||p.length>128||await ownerHash(c.scope,p)!==c.owner))return response({error:'unauthorized'},401);
 try{const n=Number(req.headers.get('content-length'));if(Number.isFinite(n)&&n>8192)throw Error('size');const a=await readJson(req);const op=u.pathname.endsWith('/pull')?'pull':u.pathname.endsWith('/check')?'check':u.pathname.endsWith('/qa-submit')?'qa_submit':u.pathname.endsWith('/qa-state')?'qa_state':u.pathname.endsWith('/qa-ack')?'qa_ack':'receipt';return response(await ddCOperate(env,c,a,op))}catch{return response({error:'rejected'},400)}
}
export {ddCConfig,ddCDispatch,ddCOperate,ddCRoute,ddCTag};

// Explicitly temporary genuine subscription verification-only. Does not activate.
// A successful real echo is recorded as a one-time proof, but subscribe still
// returns CallbackEndpointError until durable event activation is implemented.
async function ddCVerifyChallenge(env,c,delivery){
 const u=new URL(delivery.url);
 ddCFail(u.protocol==='https:'&&u.hostname===c.host&&(!u.port||u.port==='443')&&!u.username&&!u.password&&!u.hash,'host');
 const raw=delivery.secret.slice(6),key=Uint8Array.from(atob(raw),x=>x.charCodeAt(0));
 ddCFail(delivery.secret.startsWith('whsec_')&&key.length>=24&&key.length<=64&&btoa(String.fromCharCode(...key))===raw,'secret');
 const start=Date.now(),expires=Math.min(c.end,start+9500),challenge=ddCHex(crypto.getRandomValues(new Uint8Array(24))),id='msg_verification_'+ddCRandom();
 const subscription='sub_'+ddCHex(new Uint8Array(await crypto.subtle.digest('SHA-256',ddCE.encode(JSON.stringify([c.owner,c.scope,u.href,'dotdock.request_ready'])))));
 const body=JSON.stringify({type:'verification',challenge}),ts=String(Math.floor(start/1000));
 const sig=new Uint8Array(await crypto.subtle.sign('HMAC',await crypto.subtle.importKey('raw',key,{name:'HMAC',hash:'SHA-256'},false,['sign']),ddCE.encode(id+'.'+ts+'.'+body)));
 key.fill(0);
 const j={version:1,owner:c.owner,scope:c.scope,id:ddCRandom(),nonce:ddCRandom(),expires,url:u.href,headers:{'Content-Type':'application/json','Content-Length':String(ddCE.encode(body).length),'webhook-id':id,'webhook-timestamp':ts,'webhook-signature':'v1,'+btoa(String.fromCharCode(...sig)),'X-MCP-Subscription-Id':subscription},bodyB64:btoa(body)};
 const r=await ddCDispatch(env,c,{...j,tag:await ddCTag(c,'dd-job-v1',j)});
 ddCFail(Date.now()<expires&&r.status>=200&&r.status<300&&r.contentType.split(';')[0].trim().toLowerCase()==='application/json','challenge_response');
 const returned=JSON.parse(atob(r.bodyB64));ddCFail(ddCExact(returned,['challenge'])&&typeof returned.challenge==='string'&&returned.challenge.length===challenge.length,'challenge');
 const key2=await crypto.subtle.importKey('raw',crypto.getRandomValues(new Uint8Array(32)),{name:'HMAC',hash:'SHA-256'},false,['sign','verify']);
 const t=await crypto.subtle.sign('HMAC',key2,ddCE.encode(challenge));
 ddCFail(await crypto.subtle.verify('HMAC',key2,t,ddCE.encode(returned.challenge)),'challenge');
 return {verified:true,elapsed_ms:Date.now()-start,subscription_hash:subscription};
}
function ddCEventArgs(p){
 ddCFail(p&&p.name==='dotdock.request_ready'&&ddCExact(p.arguments??{},[])&&p.delivery&&ddCExact(p.delivery,['mode','url','secret'])&&p.delivery.mode==='webhook'&&typeof p.delivery.url==='string'&&p.delivery.url.length<=2048&&typeof p.delivery.secret==='string'&&p.delivery.secret.length<=96&&(p.cursor===undefined||p.cursor===null),'params');
 return p.delivery;
}
async function ddCRecordVerification(env,c,principal,p){
 ddCFail(await ownerHash(c.scope,principal)===c.owner&&env.DD_COMMISSION_VERIFY_ONLY==='enabled','unauthorized');
 await ddCDiag(env,'args_start');const d=ddCEventArgs(p),start=Date.now();await ddCDiag(env,'args_valid');
 ddCFail(start<c.end,'expired');
 await env.DB.prepare('DELETE FROM dd_commission_attempts WHERE scope=? AND expires_ms<=?').bind(c.scope,start).run();
 const attempt=await env.DB.prepare('INSERT OR IGNORE INTO dd_commission_attempts(scope,commission_id,expires_ms) VALUES(?,?,?)').bind(c.scope,c.id,c.end).run();
 ddCFail(attempt.meta.changes===1,'already_attempted');await ddCDiag(env,'attempt_reserved');
 const proof=await ddCVerifyChallenge(env,c,d),now=Date.now();
 ddCFail(proof.verified&&now<c.end,'expired');
 await env.DB.prepare('INSERT OR REPLACE INTO dd_commission_proof(scope,owner_hash,commission_id,verified_ms,elapsed_ms,expires_ms) VALUES(?,?,?,?,?,?)').bind(c.scope,c.owner,c.id,now,proof.elapsed_ms,c.end).run();await ddCDiag(env,'verified');
}
async function ddCReadVerification(env,principal){
 const c=ddCConfig(env);ddCFail(c&&env.DD_COMMISSION_VERIFY_ONLY==='enabled'&&await ownerHash(c.scope,principal)===c.owner,'unauthorized');
 const r=await env.DB.prepare('SELECT verified_ms,elapsed_ms,expires_ms FROM dd_commission_proof WHERE scope=? AND owner_hash=? AND commission_id=? AND expires_ms>?').bind(c.scope,c.owner,c.id,Date.now()).first();
 return r?{state:'verified',...r,subscription_active:false}:{state:'empty'}
}
export {ddCRecordVerification,ddCReadVerification,ddCVerifyChallenge,ddCEventArgs};

// Independent cleanup service endpoint. No commissioning job, event creation,
// subscription or read-side mutation. Exact expired probe ID only.
async function ddCProbeCleanupRoute(req,env){
 const u=new URL(req.url);if(u.pathname!=='/api/commission/cleanup-probe')return null;
 const response=(v,s=200)=>Response.json(v,{status:s,headers:{'cache-control':'no-store','x-dd-commission-origin':'worker-v1'}});
 const cfg=ddHostProbeClearCfg(env),now=Date.now(),owner=env.STATUS_OWNER_HASH,scope=env.STATUS_SCOPE,key=env.DD_CALLBACK_PROBE_CLEAR_KEY_HEX;
 if(!cfg||cfg.end-now>120000||env.DD_CALLBACK_PROBE_CLEAR_SERVICE_ACCESS!=='enabled'||env.PRIVATE_OWNER_GATE_ATTESTED!=='true'||env.STATUS_MODE!=='enabled'||!ddCOwner(owner)||!ddCID(scope)||!ddCOwner(key)||u.origin!==env.STATUS_ORIGIN||req.method!=='POST'||u.search||req.headers.get('content-type')?.split(';')[0]!=='application/json'||browser(req))return response({error:'disabled'},403);
 const p=req.headers.get('oai-authenticated-user-id');
 if(p!==null&&(!p||p.length>128||await ownerHash(scope,p)!==owner))return response({error:'unauthorized'},401);
 try{
  const a=await readJson(req);ddCFail(ddCExact(a,['owner','scope','op','time','nonce','probe_id','expires','proof']),'schema');
  const {proof,...v}=a;
  ddCFail(v.owner===owner&&v.scope===scope&&v.op==='clear_probe'&&v.probe_id===cfg.id&&v.expires===cfg.end&&ddCID(v.nonce)&&Number.isSafeInteger(v.time)&&Math.abs(v.time-Date.now())<=5000&&Date.now()<cfg.end&&await ddCCheck({key},'dd-probe-cleanup-v1',v,proof),'proof');
  const d=await env.DB.prepare('DELETE FROM dd_hostname_probes WHERE probe_id=? AND owner_hash=?').bind(cfg.id,owner).run();
  return response({state:'cleared',deleted:d.meta.changes});
 }catch{return response({error:'rejected'},400)}
}
export {ddCProbeCleanupRoute};
