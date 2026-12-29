// One supervised request only. No persistent subscription, retry, retroactive scan,
// or callback credential on the browser/device. All callbacks use paired native helper.
function ddAConfig(env,now=Date.now()){
 const c=ddCConfig(env,now),g=cfg(env,now);
 if(env.DD_ACTIVATION_MODE!=='one_request'||!c||!g||g.mode!=='commission'||env.GENERIC_SUPERVISED_ATTESTED!=='true'||g.scope!==c.scope||g.owner!==c.owner||g.origin!==c.origin||g.end!==c.end||g.end-g.start>120000)return null;
 return {...c,g,qa:env.DD_ACTIVATION_QA==='enabled'};
}
const ddAWhere='scope=? AND owner_hash=? AND commission_id=?';
const ddABind=c=>[c.scope,c.owner,c.id];
const ddASub=(env,c)=>env.DB.prepare('SELECT * FROM dd_activation WHERE '+ddAWhere).bind(...ddABind(c)).first();
const ddAOut=(env,c)=>env.DB.prepare('SELECT * FROM dd_activation_outbox WHERE '+ddAWhere).bind(...ddABind(c)).first();
async function ddAArmed(env,c){const r=await ddASub(env,c);return !!(r&&r.state==='armed'&&r.qa_synthetic===Number(c.qa)&&r.generic_start===c.g.start&&r.expires_ms===c.end&&r.expires_ms>Date.now()&&r.ciphertext)}
async function ddAActivate(env,c,principal,p){
 // Record exactly one actual signed verification, reserve commission before dispatch.
 await ddCRecordVerification(env,c,principal,p);
 ddCFail(ddAConfig(env)&&Date.now()<c.end,'expired');
 const d=ddCEventArgs(p),sub='sub_'+ddCHex(new Uint8Array(await crypto.subtle.digest('SHA-256',ddCE.encode(JSON.stringify([c.owner,c.scope,new URL(d.url).href,'dotdock.request_ready'])))));
 const proof=await env.DB.prepare('SELECT verified_ms FROM dd_commission_proof WHERE '+ddAWhere+' AND expires_ms>?').bind(...ddABind(c),Date.now()).first();
 ddCFail(proof,'challenge');const s=await ddCSeal(c,'activation',c.id,c.id,c.end,{url:new URL(d.url).href,secret:d.secret});
 const put=await env.DB.prepare("INSERT OR IGNORE INTO dd_activation(scope,owner_hash,commission_id,subscription_id,generic_start,expires_ms,verified_ms,state,iv,ciphertext,qa_synthetic) VALUES(?,?,?,?,?,?,?,'armed',?,?,?)").bind(...ddABind(c),sub,c.g.start,c.end,proof.verified_ms,s.iv,s.ct,Number(c.qa)).run();
 ddCFail(put.meta.changes===1,'already_attempted');
 return {id:sub,refreshBefore:new Date(c.end).toISOString(),cursor:null,truncated:false};
}
// Exact insert transaction only; old pending rows never become outbox entries.
async function ddAInsertRequest(env,c,insert,requestId,created,qa=false){
 const s=await ddASub(env,c);if(!s||s.qa_synthetic!==Number(qa)||c.qa!==qa||s.state!=='armed'||created<s.verified_ms||s.expires_ms<=created)return {meta:{changes:0}};
 const expires=Math.min(c.end,created+180000),eventId='evt_'+ddCRandom();
 const order=env.DB.prepare("INSERT INTO dd_activation_outbox(scope,owner_hash,commission_id,request_id,event_id,created_ms,expires_ms,state,qa_synthetic) SELECT ?,?,?,?,?,?,?,'pending',? WHERE EXISTS(SELECT 1 FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=? AND created_ms=? AND state='pending') AND EXISTS(SELECT 1 FROM dd_activation WHERE "+ddAWhere+" AND state='armed' AND qa_synthetic=? AND verified_ms<=? AND expires_ms>?)").bind(...ddABind(c),requestId,eventId,created,expires,Number(qa),c.scope,c.owner,requestId,created,...ddABind(c),Number(qa),created,created);
 const arm=env.DB.prepare("UPDATE dd_activation SET state='queued' WHERE "+ddAWhere+" AND state='armed' AND EXISTS(SELECT 1 FROM dd_activation_outbox WHERE "+ddAWhere+" AND request_id=?)").bind(...ddABind(c),...ddABind(c),requestId);
 // D1 batch is transactional. A losing concurrent submit must not leave a request.
 const remove=env.DB.prepare("DELETE FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=? AND NOT EXISTS(SELECT 1 FROM dd_activation_outbox WHERE "+ddAWhere+" AND request_id=?)").bind(c.scope,c.owner,requestId,...ddABind(c),requestId);
 const out=await env.DB.batch([insert,order,arm,remove]);return {meta:{changes:out[0]?.meta?.changes===1&&out[1]?.meta?.changes===1&&out[2]?.meta?.changes===1?1:0}};
}
async function ddAEventValid(env,c,o,now=Date.now(),pendingOnly=false){
 if(!o||o.expires_ms<=now||o.owner_hash!==c.owner)return false;
 const r=await env.DB.prepare("SELECT state,expires_ms,created_ms FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=?").bind(c.scope,c.owner,o.request_id).first();
 const s=await env.DB.prepare("SELECT * FROM generic_sessions WHERE scope=?").bind(c.scope).first();
 return !!(r&&r.expires_ms>now&&r.created_ms===o.created_ms&&(pendingOnly?r.state==='pending':['pending','claimed','ready','acknowledged'].includes(r.state))&&sessionOK(s,c.g,c.owner));
}
async function ddAQueueEvent(env,c,now=Date.now()){
 if(!ddAConfig(env,now))return;
 const s=await ddASub(env,c),o=await ddAOut(env,c);
 if(!s||s.qa_synthetic!==Number(c.qa)||s.state!=='queued'||!o||o.qa_synthetic!==Number(c.qa))return;
 if(o.state==='leased'){const j=await env.DB.prepare('SELECT expires_ms FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND job_id=? AND nonce=?').bind(c.scope,c.owner,o.job_id,o.job_nonce).first();if(!j||j.expires_ms<=now||!await ddAEventValid(env,c,o,now))await ddAFinish(env,c,o,false);return;}
 if(o.state!=='pending')return;
 if(!await ddAEventValid(env,c,o,now,true)){await ddAFinish(env,c,o,false);return;}
 const d=await ddCOpen(c,'job',{job_id:c.id,nonce:c.id,expires_ms:c.end,iv:s.iv,ciphertext:s.ciphertext},'activation');
 const raw=d.secret.slice(6),key=Uint8Array.from(atob(raw),x=>x.charCodeAt(0)),u=new URL(d.url);
 ddCFail(d.secret.startsWith('whsec_')&&key.length>=24&&key.length<=64&&btoa(String.fromCharCode(...key))===raw&&u.hostname===c.host&&u.protocol==='https:'&&!u.username&&!u.password&&!u.hash&&!u.port,'secret');
 const body=JSON.stringify({eventId:o.event_id,name:'dotdock.request_ready',timestamp:new Date(o.created_ms).toISOString(),data:{request_id:o.request_id},cursor:null}),ts=String(Math.floor(now/1000));
 const sig=new Uint8Array(await crypto.subtle.sign('HMAC',await crypto.subtle.importKey('raw',key,{name:'HMAC',hash:'SHA-256'},false,['sign']),ddCE.encode(o.event_id+'.'+ts+'.'+body)));key.fill(0);
 const j={version:1,owner:c.owner,scope:c.scope,id:ddCRandom(),nonce:ddCRandom(),expires:Math.min(c.end,now+9500),url:u.href,headers:{'Content-Type':'application/json','Content-Length':String(ddCE.encode(body).length),'webhook-id':o.event_id,'webhook-timestamp':ts,'webhook-signature':'v1,'+btoa(String.fromCharCode(...sig)),'X-MCP-Subscription-Id':s.subscription_id},bodyB64:btoa(body)};
 const job={...j,tag:await ddCTag(c,'dd-job-v1',j)},sealed=await ddCSeal(c,'job',j.id,j.nonce,j.expires,job);
 if(!ddAConfig(env)||!await ddAEventValid(env,c,o,Date.now(),true))return;
 const claim=env.DB.prepare("UPDATE dd_activation_outbox SET state='leased',job_id=?,job_nonce=? WHERE "+ddAWhere+" AND state='pending' AND expires_ms>? AND EXISTS(SELECT 1 FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=? AND state='pending' AND expires_ms>?) AND EXISTS(SELECT 1 FROM dd_activation WHERE "+ddAWhere+" AND state='queued') AND NOT EXISTS(SELECT 1 FROM dd_commission_jobs WHERE scope=?)").bind(j.id,j.nonce,...ddABind(c),Date.now(),c.scope,c.owner,o.request_id,Date.now(),...ddABind(c),c.scope);
 const put=env.DB.prepare("INSERT INTO dd_commission_jobs(scope,owner_hash,job_id,nonce,expires_ms,state,iv,ciphertext) SELECT ?,?,?,?,?,'queued',?,? WHERE EXISTS(SELECT 1 FROM dd_activation_outbox WHERE "+ddAWhere+" AND state='leased' AND job_id=? AND job_nonce=?)").bind(c.scope,c.owner,j.id,j.nonce,j.expires,sealed.iv,sealed.ct,...ddABind(c),j.id,j.nonce);
 const out=await env.DB.batch([claim,put]);ddCFail(out[0]?.meta?.changes===out[1]?.meta?.changes,'race');
}
async function ddAEventJob(env,c,r){const o=await ddAOut(env,c);return o&&o.job_id===r?.job_id&&o.job_nonce===r?.nonce?o:null}
async function ddAAllowedClaim(env,c,requestId){const o=await ddAOut(env,c),s=await ddASub(env,c);return !!(s&&s.qa_synthetic===Number(c.qa)&&['queued','used'].includes(s.state)&&o&&o.qa_synthetic===Number(c.qa)&&o.request_id===requestId&&['leased','delivered'].includes(o.state)&&await ddAEventValid(env,c,o))}
async function ddAFinish(env,c,o,delivered){
 const ops=[env.DB.prepare("UPDATE dd_activation_outbox SET state=? WHERE "+ddAWhere+" AND job_id IS ? AND job_nonce IS ? AND state IN('pending','leased')").bind(delivered?'delivered':'dead',...ddABind(c),o.job_id,o.job_nonce),env.DB.prepare("UPDATE dd_activation SET state='used',iv=NULL,ciphertext=NULL WHERE "+ddAWhere+" AND state='queued'").bind(...ddABind(c)),env.DB.prepare("DELETE FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND job_id IS ? AND nonce IS ?").bind(c.scope,c.owner,o.job_id,o.job_nonce)];
 await env.DB.batch(ops);
}
async function ddARevoke(env,c,subId){
 const s=await ddASub(env,c);if(!s||s.subscription_id!==subId)return {};
 const o=await ddAOut(env,c);
 await env.DB.batch([env.DB.prepare("UPDATE generic_sessions SET revoked=1,nonce_hash=NULL WHERE scope=? AND owner_hash=? AND start_ms=? AND expires_ms=?").bind(c.scope,c.owner,s.generic_start,s.expires_ms),env.DB.prepare("UPDATE generic_requests SET state='cancelled',transcript=NULL,view=NULL,transcript_digest=NULL,claim_id=NULL WHERE scope=? AND owner_hash=? AND request_id=? AND state IN('pending','claimed','ready')").bind(c.scope,c.owner,o?.request_id??''),env.DB.prepare("UPDATE dd_activation SET state='revoked',iv=NULL,ciphertext=NULL WHERE "+ddAWhere).bind(...ddABind(c)),env.DB.prepare("UPDATE dd_activation_outbox SET state='dead' WHERE "+ddAWhere+" AND state IN('pending','leased','delivered')").bind(...ddABind(c)),env.DB.prepare("DELETE FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND EXISTS(SELECT 1 FROM dd_activation_outbox WHERE "+ddAWhere+" AND job_id=dd_commission_jobs.job_id AND job_nonce=dd_commission_jobs.nonce)").bind(c.scope,c.owner,...ddABind(c))]);
 return {};
}
async function ddAUnsubscribe(env,c,p){
 ddCFail(p&&p.name==='dotdock.request_ready'&&ddCExact(p.arguments??{},[])&&ddCExact(p.delivery,['mode','url'])&&p.delivery.mode==='webhook'&&typeof p.delivery.url==='string'&&p.delivery.url.length<=2048,'params');
 const u=new URL(p.delivery.url);ddCFail(u.hostname===c.host&&u.protocol==='https:'&&!u.username&&!u.password&&!u.hash&&!u.port,'host');
 const sub='sub_'+ddCHex(new Uint8Array(await crypto.subtle.digest('SHA-256',ddCE.encode(JSON.stringify([c.owner,c.scope,u.href,'dotdock.request_ready'])))));
 return ddARevoke(env,c,sub);
}
async function ddACleanup(env,now=Date.now()){
 // Exact configured binding only, including after flag expiry. Never read-side.
 const id=env.DD_COMMISSION_ID,scope=env.DD_COMMISSION_SCOPE,owner=env.DD_COMMISSION_OWNER_HASH;
 if(!ddCID(id)||!ddCID(scope)||!ddCOwner(owner)||scope!==env.STATUS_SCOPE||owner!==env.STATUS_OWNER_HASH)return;
 const c={id,scope,owner},s=await ddASub(env,c);if(!s||s.expires_ms>now&&s.state!=='revoked')return;
 await ddARevoke(env,c,s.subscription_id);
 const o=await ddAOut(env,c);await env.DB.batch([env.DB.prepare('DELETE FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=?').bind(c.scope,c.owner,o?.request_id??''),env.DB.prepare('DELETE FROM dd_activation_outbox WHERE '+ddAWhere).bind(...ddABind(c)),env.DB.prepare('DELETE FROM dd_activation WHERE '+ddAWhere).bind(...ddABind(c))]);
}

function ddAClearCfg(env,now=Date.now()){
 const id=env.DD_ACTIVATION_CLEANUP_ID,end=Number(env.DD_ACTIVATION_CLEANUP_EXPIRES_MS),scope=env.DD_COMMISSION_SCOPE,owner=env.DD_COMMISSION_OWNER_HASH;
 if(env.DD_ACTIVATION_CLEANUP!=='enabled'||env.PRIVATE_OWNER_GATE_ATTESTED!=='true'||!ddCID(id)||id!==env.DD_COMMISSION_ID||!ddCID(scope)||scope!==env.STATUS_SCOPE||!ddCOwner(owner)||owner!==env.STATUS_OWNER_HASH||!Number.isSafeInteger(end)||end<=now||end-now>120000)return null;
 return {id,scope,owner,end};
}
async function ddAClear(env,principal,id){
 const c=ddAClearCfg(env);ddCFail(c&&id===c.id&&await ownerHash(c.scope,principal)===c.owner,'unauthorized');
 const s=await ddASub(env,c);if(s)await ddARevoke(env,c,s.subscription_id);await ddACleanup(env);
 return {state:'erased',records_remaining:!!await ddASub(env,c),outbox_remaining:!!await ddAOut(env,c)};
}

const ddAQAText='Compare Earth, Mars and Jupiter diameters in a bar chart.';
async function ddAQASubmit(env,c,now=Date.now()){
 ddCFail(c?.qa&&ddAConfig(env,now)?.qa,'disabled');
 const s=await ddASub(env,c);if(!s)return {state:'awaiting_activation'};
 ddCFail(s.qa_synthetic===1&&s.expires_ms===c.end&&s.generic_start===c.g.start,'disabled');
 const old=await ddAOut(env,c);if(old){ddCFail(old.qa_synthetic===1,'disabled');return {state:'submitted',request_id:old.request_id,expires_ms:old.expires_ms,qa_synthetic:true};}
 ddCFail(s.state==='armed'&&s.verified_ms<=now,'inactive');
 const db=env.DB;
 await db.prepare("INSERT OR IGNORE INTO generic_sessions(scope,owner_hash,start_ms,expires_ms) VALUES(?,?,?,?)").bind(c.scope,c.owner,c.g.start,c.end).run();
 const id=ddCRandom(),nonce=ddCRandom(),submission=ddCRandom(),digest=await hash("dotdock/generic/transcript/v1\0"+id+"\0typed\0"+ddAQAText);
 // This is a fixed internal test, not a browser request. No owner principal is synthesized.
 // The record uses legacy typed storage only; QA provenance is authoritative in outbox and claim.
 const insert=db.prepare("INSERT OR IGNORE INTO generic_requests(scope,owner_hash,request_id,submission_id,nonce_hash,created_ms,expires_ms,state,transcript,source,action,transcript_digest) SELECT ?,?,?,?,?,?,?,'pending',?,'typed','ask_dot',? WHERE EXISTS(SELECT 1 FROM generic_sessions WHERE scope=? AND owner_hash=? AND start_ms=? AND expires_ms=? AND revoked=0) AND NOT EXISTS(SELECT 1 FROM generic_requests WHERE scope=? AND owner_hash=? AND expires_ms>? AND state IN('pending','claimed'))").bind(c.scope,c.owner,id,submission,nonce,now,c.end,ddAQAText,digest,c.scope,c.owner,c.g.start,c.end,c.scope,c.owner,now);
 const w=await ddAInsertRequest(env,c,insert,id,now,true),o=await ddAOut(env,c);
 ddCFail(o&&o.qa_synthetic===1&&(w.meta.changes===1||o.request_id!==id),'inactive');
 return {state:'submitted',request_id:o.request_id,expires_ms:o.expires_ms,qa_synthetic:true};
}
async function ddAQAState(env,c,a,now=Date.now()){
 ddCFail(c?.qa&&ddAConfig(env,now)?.qa&&ddCID(a.request_id),'disabled');
 const o=await ddAOut(env,c),s=await ddASub(env,c);
 ddCFail(o?.qa_synthetic===1&&s?.qa_synthetic===1&&s.state!=='revoked'&&o.request_id===a.request_id&&o.expires_ms>now,'inactive');
 const r=await env.DB.prepare("SELECT state,view,expires_ms FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=?").bind(c.scope,c.owner,o.request_id).first();
 ddCFail(r&&r.expires_ms>now,'inactive');
 if(r.state==='ready'){const view=JSON.parse(r.view);ddCFail(specValid(view),'view');return {state:'ready',request_id:o.request_id,expires_ms:r.expires_ms,view,view_digest:await hash(r.view),qa_synthetic:true};}
 return {state:r.state,request_id:o.request_id,expires_ms:r.expires_ms,qa_synthetic:true};
}
async function ddAQAAck(env,c,a,now=Date.now()){
 const state=await ddAQAState(env,c,a,now);
 ddCFail(state.state==='ready'&&ddCOwner(a.view_digest)&&a.view_digest===state.view_digest,'view');
 const w=await env.DB.prepare("UPDATE generic_requests SET state='acknowledged',transcript=NULL,view=NULL,transcript_digest=NULL,claim_id=NULL WHERE scope=? AND owner_hash=? AND request_id=? AND state='ready' AND view=? AND expires_ms>? AND EXISTS(SELECT 1 FROM dd_activation_outbox o JOIN dd_activation s ON s.scope=o.scope AND s.owner_hash=o.owner_hash AND s.commission_id=o.commission_id WHERE o.scope=? AND o.owner_hash=? AND o.commission_id=? AND o.request_id=? AND o.qa_synthetic=1 AND s.qa_synthetic=1 AND s.state IN('queued','used') AND o.state IN('leased','delivered'))").bind(c.scope,c.owner,a.request_id,canon(state.view),now,...ddABind(c),a.request_id).run();
 ddCFail(w.meta.changes===1,'inactive');return {state:'acknowledged',request_id:a.request_id,qa_synthetic:true};
}
// Service-only deterministic cleanup of an already-revoked, completed fixed
// synthetic QA commission. Independent short-lived HMAC, no callback operation.
function ddAQAClearCfg(env,now=Date.now()){
 const id=env.DD_QA_CLEAR_ID,scope=env.DD_COMMISSION_SCOPE,owner=env.DD_COMMISSION_OWNER_HASH,key=env.DD_QA_CLEAR_KEY_HEX,end=Number(env.DD_QA_CLEAR_EXPIRES_MS);
 if(env.DD_QA_CLEAR_MODE!=='enabled'||env.PRIVATE_OWNER_GATE_ATTESTED!=='true'||env.STATUS_MODE!=='enabled'||env.DD_ACTIVATION_MODE==='one_request'||env.DD_ACTIVATION_QA==='enabled'||env.DD_COMMISSION_MODE==='enabled'||env.DD_COMMISSION_VERIFY_ONLY==='enabled'||env.EVENT_DISCOVERY_PROBE==='true'||env.GENERIC_MODE!=='discovery'||!ddCID(id)||id!==env.DD_COMMISSION_ID||!ddCID(scope)||scope!==env.STATUS_SCOPE||!ddCOwner(owner)||owner!==env.STATUS_OWNER_HASH||!ddCOwner(key)||!Number.isSafeInteger(end)||end<=now||end-now>120000)return null;
 return {id,scope,owner,key,end,origin:env.STATUS_ORIGIN};
}
async function ddAQAClearRoute(req,env){
 const u=new URL(req.url);if(u.pathname!=='/api/commission/cleanup-qa')return null;
 const response=(v,s=200)=>Response.json(v,{status:s,headers:{'cache-control':'no-store','x-dd-commission-origin':'worker-v1'}});
 const c=ddAQAClearCfg(env),now=Date.now();
 if(!c||u.origin!==c.origin||u.protocol!=='https:'||req.method!=='POST'||u.search||req.headers.get('content-type')?.split(';')[0]!=='application/json'||browser(req))return response({error:'disabled'},403);
 const principal=req.headers.get('oai-authenticated-user-id');
 if(principal!==null&&(!principal||principal.length>128||await ownerHash(c.scope,principal)!==c.owner))return response({error:'unauthorized'},401);
 try{
  const a=await readJson(req);ddCFail(ddCExact(a,['owner','scope','op','time','nonce','commission_id','expires','proof']),'schema');
  const {proof,...v}=a;ddCFail(v.owner===c.owner&&v.scope===c.scope&&v.op==='cleanup_qa'&&v.commission_id===c.id&&v.expires===c.end&&ddCID(v.nonce)&&Number.isSafeInteger(v.time)&&Math.abs(v.time-now)<=5000&&await ddCCheck(c,'dd-qa-cleanup-v1',v,proof)&&Date.now()<c.end,'auth');
  const s=await ddASub(env,c),o=await ddAOut(env,c);
  if(!s){ddCFail(!o,'orphan');return response({state:'cleared',activation:0,outbox:0,request:0,session:0,proof:0,attempt:0,replays_retained:true})}
  ddCFail(s.state==='revoked'&&s.qa_synthetic===1&&s.iv===null&&s.ciphertext===null&&o?.state==='dead'&&o.qa_synthetic===1&&ddCID(o.request_id),'inactive');
  const r=await env.DB.prepare('SELECT state,transcript,view,transcript_digest,claim_id FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=?').bind(c.scope,c.owner,o.request_id).first();
  const session=await env.DB.prepare('SELECT owner_hash,start_ms,expires_ms,revoked FROM generic_sessions WHERE scope=?').bind(c.scope).first();
  const job=await env.DB.prepare('SELECT job_id FROM dd_commission_jobs WHERE scope=? AND owner_hash=? AND job_id IS ? AND nonce IS ?').bind(c.scope,c.owner,o.job_id,o.job_nonce).first();
  ddCFail(r?.state==='acknowledged'&&r.transcript===null&&r.view===null&&r.transcript_digest===null&&r.claim_id===null&&session?.owner_hash===c.owner&&session.start_ms===s.generic_start&&session.expires_ms===s.expires_ms&&session.revoked===1&&!job,'inactive');
  // First three mutations are protected against any intervening state change.
  const gate="EXISTS(SELECT 1 FROM dd_activation s JOIN dd_activation_outbox o ON s.scope=o.scope AND s.owner_hash=o.owner_hash AND s.commission_id=o.commission_id WHERE s.scope=? AND s.owner_hash=? AND s.commission_id=? AND s.state='revoked' AND s.qa_synthetic=1 AND s.iv IS NULL AND s.ciphertext IS NULL AND o.state='dead' AND o.qa_synthetic=1 AND o.request_id=?)";
  const guard=[...ddABind(c),o.request_id],db=env.DB;
  const out=await db.batch([
   db.prepare("DELETE FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=? AND state='acknowledged' AND transcript IS NULL AND view IS NULL AND transcript_digest IS NULL AND claim_id IS NULL AND "+gate).bind(c.scope,c.owner,o.request_id,...guard),
   db.prepare("DELETE FROM generic_sessions WHERE scope=? AND owner_hash=? AND start_ms=? AND expires_ms=? AND revoked=1 AND NOT EXISTS(SELECT 1 FROM generic_requests WHERE scope=?) AND "+gate).bind(c.scope,c.owner,s.generic_start,s.expires_ms,c.scope,...guard),
   db.prepare("DELETE FROM dd_commission_proof WHERE "+ddAWhere+" AND "+gate).bind(...ddABind(c),...guard),
   db.prepare("DELETE FROM dd_commission_attempts WHERE scope=? AND commission_id=? AND "+gate).bind(c.scope,c.id,...guard),
   db.prepare("DELETE FROM dd_activation_outbox WHERE "+ddAWhere+" AND state='dead' AND qa_synthetic=1 AND request_id=? AND NOT EXISTS(SELECT 1 FROM generic_requests WHERE scope=? AND owner_hash=? AND request_id=?)").bind(...ddABind(c),o.request_id,c.scope,c.owner,o.request_id),
   db.prepare("DELETE FROM dd_activation WHERE "+ddAWhere+" AND state='revoked' AND qa_synthetic=1 AND iv IS NULL AND ciphertext IS NULL AND NOT EXISTS(SELECT 1 FROM dd_activation_outbox WHERE "+ddAWhere+")").bind(...ddABind(c),...ddABind(c))
  ]);
  ddCFail(out[0].meta.changes===1&&out[4].meta.changes===1&&out[5].meta.changes===1,'race');
  // Replays lack commission_id; intentionally leave expiry-only records rather
  // than guessing ownership. Diagnostic metadata intentionally retained.
  return response({state:'cleared',activation:out[5].meta.changes,outbox:out[4].meta.changes,request:out[0].meta.changes,session:out[1].meta.changes,proof:out[2].meta.changes,attempt:out[3].meta.changes,replays_retained:true});
 }catch{return response({error:'rejected'},400)}
}
