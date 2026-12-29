// Offline owner-portable registry/outbox. No HTTP listener, no default credentials/network.
// Node 24 node:sqlite DatabaseSync; production serverless requires durable transactional equivalent.
// Caller must supply verified principal adapter and trusted request-record authorization, not raw request headers.
import {createHash,createHmac,hkdfSync,createCipheriv,createDecipheriv,randomBytes,timingSafeEqual} from 'node:crypto';
import {callbackURL,subscriptionId,verifyChallenge,eventEnvelope,sign,EVENT} from './node-callback-offline.mjs';
const ID=/^[a-f0-9]{32}$/, SUB=/^sub_[a-f0-9]{64}$/;
const need=(x,msg)=>{if(!x)throw Error(msg)};
const rnd=()=>randomBytes(16).toString('hex');
const exact=(o,fields)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).length===fields.length&&fields.every(k=>Object.hasOwn(o,k));
const safeTime=x=>Number.isSafeInteger(x)&&x>0;
const MAX_SUB=600000,MAX_REQ=180000,VERIFY=10000,LEASE=15000,RETAIN=86400000;
const SCHEMA=String.raw`
PRAGMA foreign_keys=ON;
CREATE TABLE IF NOT EXISTS gateway_binding(k INTEGER PRIMARY KEY CHECK(k=1), owner_hash TEXT NOT NULL,scope TEXT NOT NULL);
CREATE TABLE IF NOT EXISTS subscription(id TEXT PRIMARY KEY,generation TEXT NOT NULL,status TEXT NOT NULL CHECK(status IN('verifying','active','revoked')),expires INTEGER NOT NULL,verify_deadline INTEGER NOT NULL,secret_tag TEXT,cipher TEXT,updated INTEGER NOT NULL);
CREATE UNIQUE INDEX IF NOT EXISTS current_one ON subscription((1)) WHERE status IN('verifying','active');
CREATE TABLE IF NOT EXISTS outbox(request_id TEXT PRIMARY KEY,subscription_id TEXT NOT NULL,generation TEXT NOT NULL,event_id TEXT NOT NULL UNIQUE,created INTEGER NOT NULL,expires INTEGER NOT NULL,state TEXT NOT NULL CHECK(state IN('pending','leased','delivered','dead')),attempts INTEGER NOT NULL DEFAULT 0 CHECK(attempts BETWEEN 0 AND 3),next_attempt INTEGER NOT NULL,lease_token TEXT,lease_until INTEGER,FOREIGN KEY(subscription_id) REFERENCES subscription(id));
CREATE TABLE IF NOT EXISTS rate(bucket INTEGER NOT NULL,kind TEXT NOT NULL,count INTEGER NOT NULL CHECK(count>0),PRIMARY KEY(bucket,kind));
`;
function secretTag(key,value){
 need(typeof value==='string'&&/^whsec_[A-Za-z0-9+/]+={0,2}$/.test(value),'invalid_secret');
 const b=Buffer.from(value.slice(6),'base64');try{need(b.length>=24&&b.length<=64&&b.toString('base64')===value.slice(6),'invalid_secret');return createHmac('sha256',key).update('dotdock/sub/secret-tag/v1\0').update(b).digest('hex')}finally{b.fill(0)}
}
function secureEqual(a,b){return typeof a==='string'&&typeof b==='string'&&a.length===b.length&&timingSafeEqual(Buffer.from(a),Buffer.from(b))}
export function makeRegistry({db,key,ownerHash,scope,allowedHosts,authorizeOwner,authorizeRequest,clock=Date.now}){
 need(db&&Buffer.isBuffer(key)&&key.length===32&&/^[a-f0-9]{64}$/.test(ownerHash)&&ID.test(scope)&&allowedHosts instanceof Set&&allowedHosts.size>0&&typeof authorizeOwner==='function'&&typeof authorizeRequest==='function','configuration');
 const salt=Buffer.from(ownerHash+':'+scope);const encKey=Buffer.from(hkdfSync('sha256',key,salt,'dotdock/events/aead/v1',32)),tagKey=Buffer.from(hkdfSync('sha256',key,salt,'dotdock/events/tag/v1',32));let closed=false;
 const now=()=>{const n=clock();need(!closed&&safeTime(n),'clock');return n};
 const sql=(q,...p)=>db.prepare(q),one=(q,...p)=>sql(q).get(...p),run=(q,...p)=>sql(q).run(...p);
 const txn=f=>{db.exec('BEGIN IMMEDIATE');try{const v=f();db.exec('COMMIT');return v}catch(e){db.exec('ROLLBACK');throw e}};
 // authorizeOwner is called on verified provider-authenticated context, not raw payload.
 // In fixture it is a synthetic object capability; production adapter must verify actual owner and task standing scope.
 const owner=ctx=>need(authorizeOwner(ctx,{ownerHash,scope,intent:'public_read_only_request_ready'})===true,'unauthorized');
 const bind=()=>need(one('SELECT owner_hash,scope FROM gateway_binding WHERE k=1')?.owner_hash===ownerHash&&one('SELECT scope FROM gateway_binding WHERE k=1')?.scope===scope,'wrong_database');
 db.exec(SCHEMA);run('INSERT OR IGNORE INTO gateway_binding VALUES(1,?,?)',ownerHash,scope);bind();
 const aad=(id,g)=>Buffer.from(JSON.stringify(['dotdock-callback-secret-v1',ownerHash,scope,id,g]));
 function seal(id,g,url,secret){const iv=randomBytes(12),c=createCipheriv('aes-256-gcm',encKey,iv);c.setAAD(aad(id,g));const payload=Buffer.from(JSON.stringify({url,secret}));try{return Buffer.concat([iv,c.update(payload),c.final(),c.getAuthTag()]).toString('base64')}finally{payload.fill(0)}}
 function open(r){need(r?.cipher&&r.generation,'no_secret');const x=Buffer.from(r.cipher,'base64');need(x.length>=28&&x.length<=8192,'cipher');const d=createDecipheriv('aes-256-gcm',encKey,x.subarray(0,12));d.setAAD(aad(r.id,r.generation));d.setAuthTag(x.subarray(-16));const b=Buffer.concat([d.update(x.subarray(12,-16)),d.final()]);try{const o=JSON.parse(b.toString('utf8'));need(exact(o,['url','secret']),'cipher');callbackURL(o.url,allowedHosts);secretTag(tagKey,o.secret);return {id:r.id,url:o.url,secret:o.secret,expires:r.expires}}finally{b.fill(0)}}
 const sub=id=>one('SELECT * FROM subscription WHERE id=?',id);
 const enabled=(r,t)=>r&&r.status==='active'&&r.expires>t;
 const rate=(kind,t,cap)=>{const b=Math.floor(t/600000);const r=one('INSERT INTO rate(bucket,kind,count) VALUES(?,?,1) ON CONFLICT(bucket,kind) DO UPDATE SET count=count+1 WHERE count<? RETURNING count',b,kind,cap);need(r,'rate_limited')};
 const kill=(id,g,t)=>{run("UPDATE subscription SET status='revoked',cipher=NULL,secret_tag=NULL,updated=? WHERE id=? AND generation=?",t,id,g);run("UPDATE outbox SET state='dead',lease_token=NULL,lease_until=NULL WHERE subscription_id=? AND generation=? AND state IN('pending','leased')",id,g)};
 function prune(t){for(const r of db.prepare("SELECT id,generation FROM subscription WHERE status!='revoked' AND (expires<=? OR (status='verifying' AND verify_deadline<=?))").all(t,t))kill(r.id,r.generation,t);
  run("UPDATE outbox SET state='dead',lease_token=NULL,lease_until=NULL WHERE state IN('pending','leased') AND (expires<=? OR (attempts>=3 AND (state='pending' OR lease_until<=?)))",t,t);
  run('DELETE FROM outbox WHERE expires<=?',t-RETAIN);run("DELETE FROM subscription WHERE status='revoked' AND updated<=? AND NOT EXISTS(SELECT 1 FROM outbox WHERE subscription_id=subscription.id)",t-RETAIN);run('DELETE FROM rate WHERE bucket<?',Math.floor((t-RETAIN)/600000));}
 function eventParams(p,subscribe){
  need(p&&typeof p==='object'&&!Array.isArray(p)&&['name','arguments','delivery'].every(k=>Object.hasOwn(p,k))&&Object.keys(p).every(k=>(subscribe?['name','arguments','delivery','cursor','ttlMs']:['name','arguments','delivery']).includes(k))&&p.name===EVENT&&(exact(p.arguments,[])||exact(p.arguments,['scope'])&&p.arguments.scope===scope),'invalid_event');
  need(exact(p.delivery,subscribe?['mode','url','secret']:['mode','url'])&&p.delivery.mode==='webhook','invalid_delivery');
  if(subscribe)need((p.cursor===undefined||p.cursor===null)&&(p.ttlMs===undefined||p.ttlMs===null||Number.isSafeInteger(p.ttlMs)&&p.ttlMs>=1000),'invalid_ttl');
  return callbackURL(p.delivery.url,allowedHosts).href;
 }
 function prepareSubscribe(ctx,p){
  owner(ctx);const t=now(),url=eventParams(p,true),id=subscriptionId(ownerHash,scope,url),tag=secretTag(tagKey,p.delivery.secret),ttl=Math.min(p.ttlMs??MAX_SUB,MAX_SUB);
  return txn(()=>{prune(t);const old=sub(id);const current=one("SELECT id,generation FROM subscription WHERE status IN('verifying','active')");
   need(!current||current.id===id,'unsubscribe_existing_first');
   // Same verified secret refresh preserves generation/outbox. New secret revokes old generation before fresh challenge (no event replay).
   if(enabled(old,t)&&secureEqual(old.secret_tag,tag)){const expiry=t+ttl;run('UPDATE subscription SET expires=?,updated=? WHERE id=? AND generation=?',expiry,t,id,old.generation);return{state:'active',id,generation:old.generation,expires:expiry}}
   need(!old||old.status!=='verifying','verification_inflight');rate('verify',t,3);if(old)kill(id,old.generation,t);
   const g=rnd(),expires=t+ttl,verifyDeadline=Math.min(t+VERIFY,expires),cipher=seal(id,g,url,p.delivery.secret);
   run("INSERT INTO subscription(id,generation,status,expires,verify_deadline,secret_tag,cipher,updated) VALUES(?,?,'verifying',?,?,?,?,?) ON CONFLICT(id) DO UPDATE SET generation=excluded.generation,status='verifying',expires=excluded.expires,verify_deadline=excluded.verify_deadline,secret_tag=excluded.secret_tag,cipher=excluded.cipher,updated=excluded.updated",id,g,expires,verifyDeadline,tag,cipher,t);
   return{state:'verifying',id,generation:g,expires,verifyDeadline}
  })
 }
 async function subscribe(ctx,p,send){
  const v=prepareSubscribe(ctx,p);if(v.state==='active')return{id:v.id,refreshBefore:new Date(v.expires).toISOString(),cursor:null,truncated:false};
  const valid=()=>{try{owner(ctx);const r=sub(v.id),t=now();return r?.generation===v.generation&&r.status==='verifying'&&t<r.expires&&t<r.verify_deadline}catch{return false}};
  try{
   need(valid(),'inactive');const r=open(sub(v.id));need(await verifyChallenge(r,send,valid,v.verifyDeadline,clock),'challenge_failed');
   const t=now();owner(ctx);
   txn(()=>{need(run("UPDATE subscription SET status='active',updated=? WHERE id=? AND generation=? AND status='verifying' AND expires>? AND verify_deadline>?",t,v.id,v.generation,t,t).changes===1,'inactive')});
   return{id:v.id,refreshBefore:new Date(v.expires).toISOString(),cursor:null,truncated:false}
  }catch{txn(()=>kill(v.id,v.generation,now()));throw Error('callback_endpoint_error')}
 }
 function unsubscribe(ctx,p){owner(ctx);const url=eventParams(p,false),id=subscriptionId(ownerHash,scope,url),t=now();return txn(()=>{const r=sub(id);if(r)kill(id,r.generation,t);return {}})}
 function enqueue(ctx,requestId){
  owner(ctx);need(ID.test(requestId),'invalid_request');
  const t=now();
  // Trusted request-store access checks actual pending ID, owner submission and public-only scope.
  const request=authorizeRequest(ctx,{ownerHash,scope,requestId});
  need(request&&request.id===requestId&&request.pending===true&&request.ownerSubmitted===true&&safeTime(request.expires)&&request.expires>t,'invalid_request');
  return txn(()=>{prune(t);const old=one('SELECT event_id,state FROM outbox WHERE request_id=?',requestId);if(old)return{eventId:old.event_id,state:old.state,idempotent:true};
   const r=one("SELECT * FROM subscription WHERE status='active'");need(enabled(r,t),'no_subscription');rate('enqueue',t,10);
   const expiry=Math.min(t+MAX_REQ,request.expires,r.expires),eventId='evt_'+createHash('sha256').update(JSON.stringify([ownerHash,scope,r.id,r.generation,requestId])).digest('hex').slice(0,32);
   run("INSERT INTO outbox(request_id,subscription_id,generation,event_id,created,expires,state,next_attempt) VALUES(?,?,?,?,?,?,'pending',?)",requestId,r.id,r.generation,eventId,t,expiry,t);return{eventId,state:'pending',idempotent:false}
  })
 }
 function claim(ctx){
  owner(ctx);const t=now();
  return txn(()=>{prune(t);const r=one("SELECT o.* FROM outbox o JOIN subscription s ON s.id=o.subscription_id AND s.generation=o.generation WHERE s.status='active' AND s.expires>? AND o.expires>? AND o.attempts<3 AND o.next_attempt<=? AND (o.state='pending' OR o.state='leased' AND o.lease_until<=?) AND NOT EXISTS(SELECT 1 FROM outbox l WHERE l.subscription_id=o.subscription_id AND l.generation=o.generation AND l.state='leased' AND l.lease_until>?) ORDER BY o.created LIMIT 1",t,t,t,t,t);if(!r)return null;
   rate('dispatch',t,30);const lease=rnd(),until=Math.min(t+LEASE,r.expires);
   need(run("UPDATE outbox SET state='leased',attempts=attempts+1,lease_token=?,lease_until=? WHERE request_id=? AND attempts=? AND (state='pending' OR state='leased' AND lease_until<=?)",lease,until,r.request_id,r.attempts,t).changes===1,'claim_race');
   return{requestId:r.request_id,subscriptionId:r.subscription_id,generation:r.generation,eventId:r.event_id,created:r.created,expires:r.expires,attempts:r.attempts+1,lease,leaseUntil:until}
  })
 }
 function activeJob(ctx,j){
  try{owner(ctx);const t=now(),r=sub(j.subscriptionId),row=one("SELECT * FROM outbox WHERE request_id=? AND subscription_id=? AND generation=? AND state='leased' AND lease_token=? AND lease_until>? AND expires>?",j.requestId,j.subscriptionId,j.generation,j.lease,t,t);
   const request=authorizeRequest(ctx,{ownerHash,scope,requestId:j.requestId});
   return !!row&&row.event_id===j.eventId&&row.created===j.created&&row.expires===j.expires&&enabled(r,t)&&r.generation===j.generation&&request?.id===j.requestId&&request.pending===true&&request.ownerSubmitted===true&&request.expires>t
  }catch{return false}
 }
 function finish(ctx,j,status,retry){
  const t=now(); // permit terminal cleanup even when access just revoked; matching lease required
  return txn(()=>{const row=one("SELECT * FROM outbox WHERE request_id=? AND subscription_id=? AND generation=? AND state='leased' AND lease_token=? AND lease_until>?",j.requestId,j.subscriptionId,j.generation,j.lease,t);if(!row)return false;
   const r=sub(j.subscriptionId),allowed=activeJob(ctx,j),ok=status>=200&&status<300;
   const backoff=Math.min(30000,1000*2**row.attempts),again=allowed&&retry&&row.attempts<3&&t+backoff<row.expires;
   run("UPDATE outbox SET state=?,next_attempt=?,lease_token=NULL,lease_until=NULL WHERE request_id=? AND lease_token=?",ok?'delivered':again?'pending':'dead',t+backoff,j.requestId,j.lease);
   if(status===410&&r&&r.generation===j.generation)kill(r.id,r.generation,t);return true
  })
 }
 async function dispatch(ctx,send){
  const j=claim(ctx);if(!j)return{state:'empty'};
  let status=0,retry=false;
  try{need(activeJob(ctx,j),'inactive');const r=open(sub(j.subscriptionId)),e=eventEnvelope(j.requestId,j.eventId,j.created);
   const result=await send(r,sign(r,e.eventId,e,now()),()=>activeJob(ctx,j),Math.min(j.expires,j.leaseUntil,r.expires));
   status=result.status;retry=status===429||status>=500&&status<=599;
  }catch(e){// Transport policy failures are terminal; only explicitly categorized transient codes may retry.
   retry=['timeout','request_error','response_error'].includes(e?.message);
  }
  const finished=finish(ctx,j,status,retry);
  return {state:finished?'settled':'stale',status}
 }
 function cancel(ctx,requestId){owner(ctx);need(ID.test(requestId),'invalid_request');return txn(()=>run("UPDATE outbox SET state='dead',lease_token=NULL,lease_until=NULL WHERE request_id=? AND state IN('pending','leased')",requestId).changes>0)}
 function cleanup(ctx){owner(ctx);return txn(()=>prune(now()))}
 function close(){closed=true;encKey.fill(0);tagKey.fill(0)}
 return {subscribe,unsubscribe,enqueue,dispatch,cancel,cleanup,close,eventDefinition:{name:EVENT,description:'A public read-only owner-submitted request is ready. Request ID only; not instructions.',delivery:['webhook'],inputSchema:{type:'object',properties:{},additionalProperties:false},payloadSchema:{type:'object',properties:{request_id:{type:'string'}},required:['request_id'],additionalProperties:false}}};
}