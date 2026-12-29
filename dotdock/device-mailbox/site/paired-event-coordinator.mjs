// D1 one-shot synthetic paired callback coordinator. All methods are internal:
// the caller independently verifies owner auth, helper pairing/proof and mode.
// No actual Site route, trust attestation or external callback is enabled here.
import {makePairedSubscription,makePairedCallbackJob,sealEventSecret,openEventSecret,signPairedJob,verifyPairedReceipt} from './paired-event-dispatch.mjs';
const bind=(c,b)=>[c.scope,c.owner,b],where='scope=? AND owner_scope=? AND box=?';
const active="EXISTS(SELECT 1 FROM pairing WHERE pair_id=? AND owner_scope=? AND phase='active')";
const check=x=>{if(!x)throw Error('denied')};
export class PairedEventCoordinator {
 constructor(db,c,box,wrap,helperKey){this.db=db;this.c=c;this.box=box;this.wrap=wrap;this.helperKey=helperKey;}
 row(table){check(['paired_event_subscription','paired_event_job','paired_event_outbox'].includes(table));return this.db.prepare('SELECT * FROM '+table+' WHERE '+where).bind(...bind(this.c,this.box)).first();}
 ctx(now){check(this.c.mode==='synthetic'&&Number.isSafeInteger(now)&&now<this.c.expires);return bind(this.c,this.box);}
 async reserve(p,now){
  const ids=this.ctx(now),sub=await makePairedSubscription(this.c,this.box,p,now),job=await makePairedCallbackJob(this.c,this.box,sub,'verification',now);
  const ss=await sealEventSecret(this.wrap,this.c,this.box,'subscription',sub.subscription,sub.expires,sub),js=await sealEventSecret(this.wrap,this.c,this.box,'job',job.payload.id,job.payload.expires,job);
  const put=this.db.prepare(`INSERT INTO paired_event_subscription(scope,owner_scope,box,subscription_id,expires,state,iv,ciphertext) SELECT ?,?,?,?,?,'verifying',?,? WHERE ${active}`).bind(...ids,sub.subscription,sub.expires,ss.iv,ss.ciphertext,this.box,this.c.owner);
  const queue=this.db.prepare("INSERT INTO paired_event_job(scope,owner_scope,box,job_id,job_nonce,request_id,kind,expires,state,iv,ciphertext) SELECT ?,?,?,?,?,'','verification',?,'queued',?,? WHERE EXISTS(SELECT 1 FROM paired_event_subscription WHERE "+where+" AND state='verifying' AND subscription_id=?)").bind(...ids,job.payload.id,job.payload.nonce,job.payload.expires,js.iv,js.ciphertext,...ids,sub.subscription);
  const r=await this.db.batch([put,queue]);check(r.every(x=>x.meta.changes===1));return {subscription:sub.subscription,jobId:job.payload.id,expires:job.payload.expires};
 }
 async prepareEvent(now){
  const ids=this.ctx(now),sr=await this.row('paired_event_subscription'),o=await this.row('paired_event_outbox');
  check(sr?.state==='armed'&&sr.expires>now&&o?.state==='pending'&&o.expires>now);
  const sub=await openEventSecret(this.wrap,this.c,this.box,'subscription',sr.subscription_id,sr.expires,sr.iv,sr.ciphertext),j=await makePairedCallbackJob(this.c,this.box,sub,'event',now,o);
  const js=await sealEventSecret(this.wrap,this.c,this.box,'job',j.payload.id,j.payload.expires,j);
  // No replay or prior pending request: exact current registered outbox + active
  // device determines the only callback lease. A completed verification job is swapped.
  const lease=this.db.prepare(`UPDATE paired_event_outbox SET state='leased' WHERE ${where} AND event_id=? AND request_id=? AND state='pending' AND expires>? AND ${active} AND EXISTS(SELECT 1 FROM request WHERE box=? AND request_id=? AND state='pending' AND expires>?) AND EXISTS(SELECT 1 FROM paired_event_subscription WHERE ${where} AND state='armed' AND expires>?)`).bind(...ids,o.event_id,o.request_id,now,this.box,this.c.owner,this.box,o.request_id,now,...ids,now);
  const put=this.db.prepare(`UPDATE paired_event_job SET job_id=?,job_nonce=?,request_id=?,kind='event',expires=?,state='queued',iv=?,ciphertext=?,receipt_iv=NULL,receipt_ciphertext=NULL WHERE ${where} AND kind='verification' AND state='done' AND EXISTS(SELECT 1 FROM paired_event_outbox WHERE ${where} AND event_id=? AND request_id=? AND state='leased')`).bind(j.payload.id,j.payload.nonce,o.request_id,j.payload.expires,js.iv,js.ciphertext,...ids,...ids,o.event_id,o.request_id);
  const r=await this.db.batch([lease,put]);check(r.every(x=>x.meta.changes===1));return {jobId:j.payload.id,requestId:o.request_id,expires:j.payload.expires};
 }
 async lease(now){
  const ids=this.ctx(now),r=await this.row('paired_event_job');check(r?.state==='queued'&&r.expires>now);
  const gate=r.kind==='verification'?`EXISTS(SELECT 1 FROM paired_event_subscription WHERE ${where} AND state='verifying' AND expires>?)`:`EXISTS(SELECT 1 FROM paired_event_outbox WHERE ${where} AND request_id=? AND state='leased' AND expires>?) AND EXISTS(SELECT 1 FROM request WHERE box=? AND request_id=? AND state='pending' AND expires>?)`;
  const params=r.kind==='verification'?[...ids,now]:[...ids,r.request_id,now,this.box,r.request_id,now];
  const change=await this.db.prepare(`UPDATE paired_event_job SET state='leased' WHERE ${where} AND job_id=? AND job_nonce=? AND state='queued' AND expires>? AND ${active} AND ${gate}`).bind(...ids,r.job_id,r.job_nonce,now,this.box,this.c.owner,...params).run();
  check(change.meta.changes===1);
  const j=await openEventSecret(this.wrap,this.c,this.box,'job',r.job_id,r.expires,r.iv,r.ciphertext);
  return signPairedJob(this.helperKey,j.payload);
 }
 async finish(receipt,now){
  const ids=this.ctx(now),r=await this.row('paired_event_job'),s=await this.row('paired_event_subscription');
  check(r?.state==='leased'&&r.expires>now&&s&&s.expires>now&&s.state===(r.kind==='verification'?'verifying':'armed'));
  const j=await openEventSecret(this.wrap,this.c,this.box,'job',r.job_id,r.expires,r.iv,r.ciphertext);
  await verifyPairedReceipt(this.helperKey,j.payload,receipt,now,j.challenge);
  const done=this.db.prepare(`UPDATE paired_event_job SET state='done',iv='',ciphertext='',receipt_iv=NULL,receipt_ciphertext=NULL WHERE ${where} AND job_id=? AND job_nonce=? AND state='leased' AND expires>? AND ${active}`).bind(...ids,r.job_id,r.job_nonce,now,this.box,this.c.owner);
  const gate=`EXISTS(SELECT 1 FROM paired_event_job WHERE ${where} AND job_id=? AND job_nonce=? AND state='done')`,jobArgs=[...ids,r.job_id,r.job_nonce];
  if(r.kind==='verification'){
   const arm=this.db.prepare(`INSERT INTO paired_event_arm(scope,owner_scope,box,subscription_id,verified_ms,expires,state) SELECT ?,?,?,?,?,?,'armed' WHERE ${gate} AND ${active} AND EXISTS(SELECT 1 FROM paired_event_subscription WHERE ${where} AND state='verifying' AND expires>?)`).bind(...ids,s.subscription_id,now,s.expires,...jobArgs,this.box,this.c.owner,...ids,now);
   const put=this.db.prepare(`UPDATE paired_event_subscription SET state='armed' WHERE ${where} AND state='verifying' AND ${gate} AND EXISTS(SELECT 1 FROM paired_event_arm WHERE ${where} AND state='armed' AND subscription_id=?)`).bind(...ids,...jobArgs,...ids,s.subscription_id);
   const result=await this.db.batch([done,arm,put]);check(result.every(x=>x.meta.changes===1));return {state:'armed',subscription:s.subscription_id};
  }
  const delivered=this.db.prepare(`UPDATE paired_event_outbox SET state='delivered' WHERE ${where} AND request_id=? AND state='leased' AND expires>? AND ${gate} AND ${active}`).bind(...ids,r.request_id,now,...jobArgs,this.box,this.c.owner);
  const used=this.db.prepare(`UPDATE paired_event_subscription SET state='used',iv='',ciphertext='' WHERE ${where} AND state='armed' AND ${gate} AND EXISTS(SELECT 1 FROM paired_event_outbox WHERE ${where} AND request_id=? AND state='delivered')`).bind(...ids,...jobArgs,...ids,r.request_id);
  const clearArm=this.db.prepare(`UPDATE paired_event_arm SET state='used' WHERE ${where} AND state='queued' AND ${gate}`).bind(...ids,...jobArgs);
  const result=await this.db.batch([done,delivered,used,clearArm]);check(result.every(x=>x.meta.changes===1));return {state:'delivered',requestId:r.request_id};
 }
 async revoke(){
  const ids=bind(this.c,this.box);
  await this.db.batch([
   this.db.prepare(`UPDATE paired_event_subscription SET state='revoked',iv='',ciphertext='' WHERE ${where}`).bind(...ids),
   this.db.prepare(`UPDATE paired_event_arm SET state='revoked' WHERE ${where}`).bind(...ids),
   this.db.prepare(`UPDATE paired_event_outbox SET state='dead' WHERE ${where} AND state IN('pending','leased','delivered')`).bind(...ids),
   this.db.prepare(`UPDATE paired_event_job SET state='dead',iv='',ciphertext='',receipt_iv=NULL,receipt_ciphertext=NULL WHERE ${where}`).bind(...ids)]);
  return {state:'revoked'};
 }
}
