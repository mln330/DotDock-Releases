// Exact D1-compatible candidate, isolated. Only synthetic view output is allowed.
// Routes intentionally not published. Real customer data needs separately
// authorized production interface and secure local display verification.
import {beginOwnerPairing,confirmOwner,confirmDevice,finishPairing} from './deps/site/pairing-crypto.mjs';
import {validOwnerStatus} from './owner-status.mjs';
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
const hex=(v,n)=>typeof v==='string'&&v.length===n&&/^[0-9a-f]+$/.test(v);
const bytes=v=>Uint8Array.from(v.match(/../g),x=>parseInt(x,16)),hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const must=v=>{if(!v)throw Error('denied')};
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const eq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let dif=0;for(let i=0;i<64;i++)dif|=a.charCodeAt(i)^b.charCodeAt(i);return dif===0};
const SK=30000,TTL=120000;const rid=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const safe=t=>Number.isSafeInteger(t)&&t>0;
const aad=(box,owner)=>E.encode(JSON.stringify(['dotdock/durable/active/v1',box,owner]));
async function aes(k){must(hex(k,64));return crypto.subtle.importKey('raw',bytes(k),'AES-GCM',false,['encrypt','decrypt'])}
async function sealKeys(k,wrap){const iv=crypto.getRandomValues(new Uint8Array(12));return JSON.stringify([hx(iv),hx(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad(k.box,k.ownerScope)},await aes(wrap),E.encode(JSON.stringify(k))))]);}
async function openKeys(row,wrap){
 const a=JSON.parse(row.sealed);must(Array.isArray(a)&&a.length===2&&hex(a[0],24)&&typeof a[1]==='string'&&a[1].length<=2048&&a[1].length%2===0&&hex(a[1],a[1].length));
 const x=JSON.parse(D.decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(a[0]),additionalData:aad(row.box,row.owner)},await aes(wrap),bytes(a[1]))));
 must(x.box===row.box&&x.ownerScope===row.owner&&hex(x.reader,64)&&hex(x.status,64)&&hex(x.writer,64));return x;
}
async function readMac(reader,box,ts,n){const k=await crypto.subtle.importKey('raw',bytes(reader),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode('read\n'+box+'\n'+ts+'\n'+n)))}
// A device-authorized unlink is an idempotent operation on one immutable
// random box. The request and receipt use distinct HMAC domains, bound to
// the TLS origin, owner and box. Neither can authenticate a read or pairing.
async function unlinkMac(reader,domain,origin,owner,box){
 const k=await crypto.subtle.importKey('raw',bytes(reader),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 return hx(await crypto.subtle.sign('HMAC',k,E.encode(domain+'\n'+origin+'\n'+owner+'\n'+box)))
}
async function unlinkProofHash(proof){return hx(await crypto.subtle.digest('SHA-256',E.encode(proof)))}
async function unlinkTokens(k,origin,owner,box){
 const proof=await unlinkMac(k.reader,'dotdock/durable/unlink/request/v1',origin,owner,box);
 return {hash:await unlinkProofHash(proof),receipt:await unlinkMac(k.reader,'dotdock/durable/unlink/receipt/v1',origin,owner,box)}
}
async function encodeView(k,seq,text,now,expires=now+TTL){
 must(safe(expires)&&expires>now&&expires<=now+TTL);const e=[1,k.box,seq,now,expires],iv=crypto.getRandomValues(new Uint8Array(12));const c=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:E.encode(JSON.stringify(e)),tagLength:128},await aes(k.status),E.encode(text)));
 return JSON.stringify([...e,hx(iv),hx(c.slice(0,-16)),hx(c.slice(-16))])
}
export class DurableD1{
 constructor(db,wrap){must(hex(wrap,64));this.db=db;this.wrap=wrap}
 async row(box){must(hex(box,32));const r=await this.db.prepare('SELECT * FROM durable_link WHERE box=?').bind(box).first();must(r);return r}
 async begin(offer,owner,now=Date.now()){
  must(hex(owner,64)&&safe(now));const p=await beginOwnerPairing(offer,owner,this.wrap,now);
  await this.db.prepare("UPDATE durable_link SET phase='revoked',sealed='',public_response='',publish_id='',revision=revision+1 WHERE phase='pending' AND offer_expires<=?").bind(now).run();
  const r=await this.db.prepare("INSERT OR IGNORE INTO durable_link(box,owner,phase,offer_expires,revision,sealed,public_response) SELECT ?,?,'pending',?,1,?,? WHERE NOT EXISTS(SELECT 1 FROM durable_link WHERE owner=? AND phase='pending' AND offer_expires>?) AND (SELECT COUNT(*) FROM durable_link WHERE owner=? AND phase='active')<8").bind(offer.pairId,owner,offer.expires,JSON.stringify(p.pending),JSON.stringify(p.response),owner,now,owner).run();
  must(r.meta.changes===1);return {response:p.response,code:p.ownerCode};
 }
 async offerResponse(box,now=Date.now()){const r=await this.row(box);must(r.phase==='pending'&&r.offer_expires>now&&r.public_response);return JSON.parse(r.public_response)}
 async ownerAccept(box,owner,code,now=Date.now()){must(hex(owner,64));return this.confirm(box,owner,code,now,true)}
 async deviceAccept(box,proof,now=Date.now()){must(hex(proof,64));return this.confirm(box,null,proof,now,false)}
 async confirm(box,owner,input,now,isOwner){
  const r=await this.row(box);must(r.phase==='pending'&&r.offer_expires>now&&r.attempts<5&&(!isOwner||r.owner===owner));
  let p;try{p=isOwner?await confirmOwner(JSON.parse(r.sealed),owner,input,this.wrap,now):await confirmDevice(JSON.parse(r.sealed),input,this.wrap,now)}
  catch{await this.db.prepare("UPDATE durable_link SET attempts=attempts+1 WHERE box=? AND owner=? AND revision=? AND phase='pending' AND attempts<5").bind(box,r.owner,r.revision).run();throw Error('denied')}
  let active=null;try{active=await finishPairing(p,r.owner,this.wrap,now)}catch{}
  // Pending expires only gate enrollment. Activation consumes proof via CAS.
  const phase=active?'active':'pending',sealed=active?await sealKeys(active,this.wrap):JSON.stringify(p);
  const q=await this.db.prepare("UPDATE durable_link SET phase=?,sealed=?,public_response=CASE WHEN ?='active' THEN '' ELSE public_response END,activated_ms=CASE WHEN ?='active' THEN ? ELSE activated_ms END,revision=revision+1 WHERE box=? AND owner=? AND revision=? AND phase='pending' AND offer_expires>? AND attempts<5 AND (?!='active' OR (SELECT COUNT(*) FROM durable_link WHERE owner=? AND phase='active')<8)").bind(phase,sealed,phase,phase,now,box,r.owner,r.revision,now,phase,r.owner).run();
  must(q.meta.changes===1);return {phase};
 }
 async read(a,now=Date.now()){
  must(exact(a,['box','ts','nonce','proof'])&&hex(a.box,32)&&hex(a.nonce,32)&&safe(a.ts)&&safe(now)&&Math.abs(now-a.ts)<=SK);
  const r=await this.row(a.box);must(r.phase==='active');const k=await openKeys(r,this.wrap);must(eq(a.proof,await readMac(k.reader,a.box,a.ts,a.nonce)));
  const active="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')", receipt=rid();
  // Insert exactly one nonce under active lease. Select only if this insert won:
  // D1 batch is atomic; bind an independently generated receipt, not changes().
  const out=await this.db.batch([
   this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(a.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${active}`).bind(a.box,a.nonce,Math.max(a.ts,now)+2*SK,receipt,a.box,a.box,r.owner,r.revision),
   this.db.prepare(`SELECT wire FROM durable_view WHERE box=? AND expires>? AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?) AND ${active}`).bind(a.box,now,a.box,a.nonce,receipt,a.box,r.owner,r.revision)
  ]);
  must(out[1].meta.changes===1);return out[2].results?.[0]?.wire??null;
 }
 async publishSynthetic(owner,box,txt,now=Date.now()){
  must(typeof txt==='string'&&txt.startsWith('SYNTHETIC:')&&E.encode(txt).length<=1000);
  return this.publishWire(owner,box,txt,now);
 }
 // Native synthetic fixture only. Real personal data is never accepted here.
 async publishNativeSynthetic(owner,box,view,now=Date.now()){
  must(exact(view,['version','view_id','title','nodes'])&&view.version===2&&typeof view.view_id==='string'&&/^synthetic-[a-z0-9-]{1,42}$/.test(view.view_id)&&typeof view.title==='string'&&view.title.startsWith('Synthetic ')&&view.title.length<=48&&Array.isArray(view.nodes)&&view.nodes.length===1);
  const n=view.nodes[0];must(exact(n,['type','icon','label','value','detail'])&&n.type==='hero'&&n.icon==='check'&&typeof n.detail==='string'&&n.detail.length<=64&&typeof n.label==='string'&&n.label.length<=48&&typeof n.value==='string'&&n.value.length<=24);
  return this.publishWire(owner,box,JSON.stringify(view),now);
 }
 // Explicit private owner-data capability supplied by the hosting adapter.
 // Keep the existing synthetic route's scope unchanged.
 async publishOwnerStatus(owner,box,status,authorized,now=Date.now()){
  must(authorized===true&&validOwnerStatus(status));return this.publishWire(owner,box,JSON.stringify(status),now);
 }
 async publishWire(owner,box,txt,now){
  must(hex(owner,64)&&hex(box,32)&&safe(now)&&E.encode(txt).length<=6800);
  const r=await this.row(box);must(r.phase==='active'&&r.owner===owner);const k=await openKeys(r,this.wrap),seq=r.seq+1;must(safe(seq));
  const wire=await encodeView(k,seq,txt,now), pub=rid();
  const guard="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active' AND seq=? AND publish_id=?)";
  const res=await this.db.batch([
   this.db.prepare("UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND owner=? AND revision=? AND seq=? AND phase='active'").bind(seq,pub,box,owner,r.revision,r.seq),
   this.db.prepare(`INSERT INTO durable_view(box,seq,expires,wire) SELECT ?,?,?,? WHERE ${guard} ON CONFLICT(box) DO UPDATE SET seq=excluded.seq,expires=excluded.expires,wire=excluded.wire WHERE excluded.seq>durable_view.seq`).bind(box,seq,now+TTL,wire,box,owner,r.revision,seq,pub)
  ]);
  must(res[0].meta.changes===1&&res[1].meta.changes===1);return seq;
 }
 // Signed receipt survives network loss without retaining any device reader
 // key or bearer proof. The immutable tombstone is valid only for an already
 // revoked exact box. Existing old revoked rows without a receipt fail closed.
 async unlinkReceipt(row,proof){
  must(row.phase==='revoked'&&hex(proof,64));
  const x=await this.db.prepare('SELECT proof_hash,receipt FROM durable_unlink_receipt WHERE box=? AND owner=?').bind(row.box,row.owner).first();
  must(x&&eq(x.proof_hash,await unlinkProofHash(proof))&&hex(x.receipt,64));
  return {unlinked:true,receipt:x.receipt}
 }
 async deviceUnlink(origin,a){
  must(typeof origin==='string'&&/^https:\/\/[a-z0-9.-]+\.chatgpt\.site$/.test(origin)&&exact(a,['box','proof'])&&hex(a.box,32)&&hex(a.proof,64));
  let r=await this.row(a.box);
  if(r.phase==='revoked')return this.unlinkReceipt(r,a.proof);
  must(r.phase==='active');
  const k=await openKeys(r,this.wrap),expected=await unlinkMac(k.reader,'dotdock/durable/unlink/request/v1',origin,r.owner,r.box);
  must(eq(expected,a.proof));
  const tokens=await unlinkTokens(k,origin,r.owner,r.box);
  await this.revokeBound(r,tokens);
  r=await this.row(a.box);
  return this.unlinkReceipt(r,a.proof);
 }
 async revokeBound(r,tokens){
  const box=r.box,owner=r.owner,guard="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND phase='revoked' AND revision=?)";
  const next=r.revision+1;must(safe(next));
  // Existing work, voice and event revocation triggers erase all scoped
  // ciphertext/subscription secrets in this same transaction.
  const q=[
   this.db.prepare("UPDATE durable_link SET phase='revoked',sealed='',public_response='',publish_id='',revision=revision+1 WHERE box=? AND owner=? AND revision=? AND phase IN ('pending','active') RETURNING box").bind(box,owner,r.revision),
   this.db.prepare(`DELETE FROM durable_view WHERE box=? AND ${guard}`).bind(box,box,owner,next),
   this.db.prepare(`DELETE FROM durable_nonce WHERE box=? AND ${guard}`).bind(box,box,owner,next)
  ];
  if(tokens)q.push(this.db.prepare(`INSERT OR IGNORE INTO durable_unlink_receipt(box,owner,proof_hash,receipt) SELECT ?,?,?,? WHERE ${guard}`).bind(box,owner,tokens.hash,tokens.receipt,box,owner,next));
  const out=await this.db.batch(q);
  if(out[0].results?.length===1&&out[0].results[0].box===box)return true;
  // Concurrent owner/device revoke of same link is safe and idempotent,
  // but only an independently verified revoked row can produce a receipt.
  const now=await this.row(box);must(now.owner===owner&&now.phase==='revoked');return true
 }
 async revoke(owner,box,origin=null){
  must(hex(owner,64)&&hex(box,32));const r=await this.row(box);must(r.owner===owner&&(r.phase==='pending'||r.phase==='active'));
  let tokens=null;
  if(r.phase==='active'&&origin!==null){
   must(typeof origin==='string'&&/^https:\/\/[a-z0-9.-]+\.chatgpt\.site$/.test(origin));
   tokens=await unlinkTokens(await openKeys(r,this.wrap),origin,owner,box)
  }
  return this.revokeBound(r,tokens);
 }

}
export {openKeys,encodeView};
