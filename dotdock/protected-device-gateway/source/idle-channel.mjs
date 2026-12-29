import {DurableD1,openKeys} from './durable-d1.mjs';
import {IdleTTL,IdleScope,IdleAction,IdlePublic,idleBit,idleTopics,idleCardKey,validIdleTime,validIdlePayload} from './idle-schema.mjs';
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s),bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16)),hx=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
const rid=()=>hx(crypto.getRandomValues(new Uint8Array(16))),must=v=>{if(!v)throw Error('denied')},safe=n=>Number.isSafeInteger(n)&&n>=0;
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const eq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let n=0;for(let i=0;i<64;i++)n|=a.charCodeAt(i)^b.charCodeAt(i);return n===0};
const dbNow="(CAST(strftime('%s','now') AS INTEGER)*1000+CAST(substr(strftime('%f','now'),4,3) AS INTEGER))";
const lease="EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active')";
const active="EXISTS(SELECT 1 FROM durable_link l JOIN protected_idle_grant g ON l.box=g.box AND l.owner=g.owner AND l.revision=g.revision WHERE l.box=? AND l.owner=? AND l.revision=? AND l.phase='active' AND g.grant_id=? AND g.mask>0)";
const args=r=>[r.box,r.owner,r.revision],bind=(r,g)=>[...args(r),g.grant_id];
const topicsOf=g=>g.topics?g.topics.split(','):[];
const bound=(x,r)=>x?.verified===true&&x.owner===r.owner&&x.box===r.box&&x.revision===r.revision&&hex(x.digest,64);
async function mac(key,txt){const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(txt)))}
async function aes(key){const k=await crypto.subtle.importKey('raw',bytes(key),'HKDF',false,['deriveKey']);return crypto.subtle.deriveKey({name:'HKDF',hash:'SHA-256',salt:new Uint8Array(0),info:E.encode('dotdock/idle/v1')},k,{name:'AES-GCM',length:256},false,['encrypt','decrypt'])}
const sha=async txt=>hx(await crypto.subtle.digest('SHA-256',E.encode(txt)));
export const idleReadText=(o,r,a)=>['dotdock/idle/read/v1',o,r.owner,r.box,a.ts,a.nonce,a.last].join('\n');
export const idleReceiptText=(o,r,a,seq,digest)=>['dotdock/idle/read-receipt/v1',o,r.owner,r.box,a.nonce,seq,digest].join('\n');
async function encode(k,o,r,g,seq,payload,issued,expires){
 const meta=['dotdock/idle/v1',o,r.owner,r.box,r.revision,g.grant_id,seq,issued,expires],iv=crypto.getRandomValues(new Uint8Array(12)),raw=E.encode(JSON.stringify(payload));
 try{const c=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:E.encode(JSON.stringify(meta)),tagLength:128},await aes(k.status),raw));const wire=JSON.stringify([...meta,hx(iv),hx(c.subarray(0,-16)),hx(c.subarray(-16))]);must(E.encode(wire).length<=9000);return wire}finally{raw.fill(0)}
}
function envelope(w,o,r,g){
 must(typeof w==='string'&&E.encode(w).length<=9000);const f=JSON.parse(w);
 must(Array.isArray(f)&&f.length===12&&f[0]==='dotdock/idle/v1'&&f[1]===o&&f[2]===r.owner&&f[3]===r.box&&f[4]===r.revision&&f[5]===g.grant_id&&safe(f[6])&&f[6]>0&&validIdleTime(f[7])&&validIdleTime(f[8])&&f[8]>f[7]&&f[8]-f[7]<=IdleTTL&&hex(f[9],24)&&typeof f[10]==='string'&&f[10].length<=8192&&f[10].length%2===0&&hex(f[10],f[10].length)&&hex(f[11],32));
 return f;
}
async function decode(k,f,g){
 const raw=new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(f[9]),additionalData:E.encode(JSON.stringify(f.slice(0,9))),tagLength:128},await aes(k.status),bytes(f[10]+f[11])));
 try{const v=JSON.parse(D.decode(raw));must(validIdlePayload(v,f[7],g.mask,topicsOf(g)));return v}finally{raw.fill(0)}
}
export class IdleChannel {
 constructor({db,wrap,origin,authorizeConsent,verifyProtectedHardware,authorizePublisher}){
  must(typeof origin==='string'&&/^https:\/\/[a-z0-9.-]+\.chatgpt\.site$/.test(origin)&&typeof authorizeConsent==='function'&&typeof verifyProtectedHardware==='function'&&typeof authorizePublisher==='function');
  Object.assign(this,{db,wrap,origin,consent:authorizeConsent,hardware:verifyProtectedHardware,publisher:authorizePublisher,link:new DurableD1(db,wrap)});
 }
 async currentConsent(r,category,principal){
  const c=await this.consent({principal,owner:r.owner,box:r.box,revision:r.revision,scope:IdleScope,category});
  must(bound(c,r)&&c.scope===IdleScope&&c.category===category&&(category===IdleAction?c.topics===undefined:idleTopics(c.topics)));return c;
 }
 async currentHardware(r,principal){
  const h=await this.hardware({principal,owner:r.owner,box:r.box,revision:r.revision,scope:IdleScope});
  must(bound(h,r)&&h.protectedStorage===true&&h.privateDisplay===true);return h
 }
 async getGrant(r){return this.db.prepare('SELECT * FROM protected_idle_grant WHERE box=? AND owner=? AND revision=?').bind(...args(r)).first()}
 async checkGrant(r,g,principal){
  must(r.phase==='active'&&g&&hex(g.grant_id,32)&&Number.isSafeInteger(g.mask)&&g.mask>=1&&g.mask<=3);
  const h=await this.currentHardware(r,principal);must(eq(h.digest,g.attestation_digest));
  if(g.mask&1){const c=await this.currentConsent(r,IdleAction,principal);must(eq(c.digest,g.action_digest))}
  if(g.mask&2){const c=await this.currentConsent(r,IdlePublic,principal);must(eq(c.digest,g.public_digest)&&c.topics.join(',')===g.topics)}
  return g;
 }
 async active(box,principal){const r=await this.link.row(box),g=await this.getGrant(r);return {r,g:await this.checkGrant(r,g,principal)}}
 async rotate(r,old,g,now){
  const changes=await this.db.batch([
   this.db.prepare(`INSERT INTO protected_idle_grant(box,owner,revision,grant_id,mask,action_digest,public_digest,topics,attestation_digest,changed_ms) SELECT ?,?,?,?,?,?,?,?,?,? WHERE ${lease}
    ON CONFLICT(box) DO UPDATE SET grant_id=excluded.grant_id,mask=excluded.mask,action_digest=excluded.action_digest,public_digest=excluded.public_digest,topics=excluded.topics,attestation_digest=excluded.attestation_digest,changed_ms=excluded.changed_ms
    WHERE protected_idle_grant.owner=? AND protected_idle_grant.revision=? AND protected_idle_grant.grant_id=?`).bind(...args(r),g.grant_id,g.mask,g.action_digest,g.public_digest,g.topics,g.attestation_digest,now,...args(r),r.owner,r.revision,old?.grant_id??''),
   this.db.prepare(`DELETE FROM protected_idle_view WHERE box=? AND EXISTS(SELECT 1 FROM protected_idle_grant WHERE box=? AND owner=? AND revision=? AND grant_id=?)`).bind(r.box,...args(r),g.grant_id)
  ]);must(changes[0].meta.changes===1);
 }
 async grant(principal,box,category,now=Date.now()){
  const bit=idleBit(category);must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&bit&&validIdleTime(now));
  const r=await this.link.row(box);must(r.phase==='active'&&r.owner===principal.owner);
  const c=await this.currentConsent(r,category,principal),h=await this.currentHardware(r,principal),old=await this.getGrant(r);
  if(old?.mask){must(!(old.mask&bit));await this.checkGrant(r,old,principal)}
  const g={grant_id:rid(),mask:(old?.mask??0)|bit,action_digest:bit===1?c.digest:old?.action_digest??'',public_digest:bit===2?c.digest:old?.public_digest??'',topics:bit===2?c.topics.join(','):old?.topics??'',attestation_digest:h.digest};
  must(!(g.mask===3&&eq(g.action_digest,g.public_digest)));await this.rotate(r,old,g,now);return {grant_id:g.grant_id,scope:IdleScope,category};
 }
 async revoke(principal,box,category,now=Date.now()){
  const bit=idleBit(category);must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&bit&&validIdleTime(now));
  const r=await this.link.row(box);must(r.phase==='active'&&r.owner===principal.owner);const old=await this.getGrant(r);must(old&&(old.mask&bit));
  const g={...old,grant_id:rid(),mask:old.mask&~bit,action_digest:bit===1?'':old.action_digest,public_digest:bit===2?'':old.public_digest,topics:bit===2?'':old.topics,attestation_digest:(old.mask&~bit)?old.attestation_digest:''};
  await this.rotate(r,old,g,now);return {revoked:true,category};
 }
 async prune(r,now){await this.db.prepare(`DELETE FROM protected_idle_view WHERE box=? AND (expires<=? OR expires<=${dbNow})`).bind(r.box,now).run()}
 async publish(principal,box,payload,now=Date.now()){
  must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&validIdleTime(now));
  const {r,g}=await this.active(box,principal);must(r.owner===principal.owner&&validIdlePayload(payload,now,g.mask,topicsOf(g)));
  must(await this.publisher({principal,owner:r.owner,box:r.box,revision:r.revision,scope:IdleScope,mask:g.mask,grant_id:g.grant_id})===true);
  const k=await openKeys(r,this.wrap);await this.prune(r,now);
  const old=await this.db.prepare('SELECT wire FROM protected_idle_view WHERE box=? AND grant_id=? AND expires>?').bind(box,g.grant_id,now).first();
  if(old?.wire){
   const f=envelope(old.wire,this.origin,r,g),prev=await decode(k,f,g);
   // Same public headline/idea cannot silently reset observation/expiry;
   // trends may advance authoritative coverage, but never backwards.
   for(const card of payload.cards){
    const prior=prev.cards.find(c=>c.id===card.id||idleCardKey(c)===idleCardKey(card));
    if(prior){must(card.kind===prior.kind&&idleCardKey(card)===idleCardKey(prior)&&card.observed_ms>=prior.observed_ms);if(card.kind==='headline'||card.kind==='idea')must(card.observed_ms===prior.observed_ms&&card.expires_ms<=prior.expires_ms)}
   }
  }
  const expires=payload.cards.length?Math.min(now+IdleTTL,Math.max(...payload.cards.map(c=>c.expires_ms))):now+IdleTTL;
  const seq=r.seq+1,pub=rid();must(safe(seq)&&validIdleTime(expires));
  const wire=await encode(k,this.origin,r,g,seq,payload,now,expires);
  await this.checkGrant(r,g,principal);
  const out=await this.db.batch([
   this.db.prepare(`UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND seq=? AND ${active} AND ?>${dbNow}`).bind(seq,pub,box,r.seq,...bind(r,g),expires),
   this.db.prepare(`INSERT INTO protected_idle_view(box,grant_id,seq,expires,wire) SELECT ?,?,?,?,? WHERE ${active} AND EXISTS(SELECT 1 FROM durable_link WHERE box=? AND seq=? AND publish_id=?) ON CONFLICT(box) DO UPDATE SET grant_id=excluded.grant_id,seq=excluded.seq,expires=excluded.expires,wire=excluded.wire WHERE excluded.seq>protected_idle_view.seq`).bind(box,g.grant_id,seq,expires,wire,...bind(r,g),box,seq,pub)
  ]);must(out[0].meta.changes===1&&out[1].meta.changes===1);return {published:true,seq,expires}
 }
 async read(a,now=Date.now()){
  must(exact(a,['box','ts','nonce','last','proof'])&&hex(a.box,32)&&hex(a.nonce,32)&&validIdleTime(a.ts)&&validIdleTime(now)&&Math.abs(now-a.ts)<=30000&&safe(a.last));
  const {r,g}=await this.active(a.box),k=await openKeys(r,this.wrap);must(a.last<=r.seq&&eq(a.proof,await mac(k.reader,idleReadText(this.origin,r,a))));
  await this.prune(r,now);const receipt=rid(),b=bind(r,g);
  const out=await this.db.batch([
   this.db.prepare('DELETE FROM durable_nonce WHERE box=? AND until_ms<=?').bind(r.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${active}`).bind(r.box,a.nonce,Math.max(now,a.ts)+60000,receipt,r.box,...b),
   this.db.prepare(`SELECT wire,seq,expires FROM protected_idle_view WHERE box=? AND grant_id=? AND expires>? AND expires>${dbNow} AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?) AND ${active}`).bind(r.box,g.grant_id,now,r.box,a.nonce,receipt,...b)
  ]);must(out[1].meta.changes===1);const row=out[2].results?.[0];if(!row)return null;
  let wire=row.wire,f=envelope(wire,this.origin,r,g),seq=f[6];
  must(seq===row.seq&&f[8]===row.expires&&f[7]<=now&&f[8]>now);
  if(seq<=a.last){
   const payload=await decode(k,f,g),next=r.seq+1,pub=rid();must(safe(next));
   wire=await encode(k,this.origin,r,g,next,payload,f[7],f[8]);
   await this.checkGrant(r,g);
   const changed=await this.db.batch([
    this.db.prepare(`UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND seq=? AND ${active} AND EXISTS(SELECT 1 FROM protected_idle_view WHERE box=? AND grant_id=? AND seq=? AND expires>? AND expires>${dbNow})`).bind(next,pub,r.box,r.seq,...b,r.box,g.grant_id,seq,now),
    this.db.prepare(`UPDATE protected_idle_view SET seq=?,wire=? WHERE box=? AND grant_id=? AND seq=? AND expires>? AND expires>${dbNow} AND ${active} AND EXISTS(SELECT 1 FROM durable_link WHERE box=? AND seq=? AND publish_id=?)`).bind(next,wire,r.box,g.grant_id,seq,now,...b,r.box,next,pub)
   ]);must(changed[0].meta.changes===1&&changed[1].meta.changes===1);seq=next;
  }
  // A fresh nonce-bound receipt over exact returned bytes. Recheck active
  // grant and current ciphertext after asynchronous cryptography.
  const proof=await mac(k.reader,idleReceiptText(this.origin,r,a,seq,await sha(wire)));
  await this.checkGrant(r,g);
  const final=await this.db.prepare(`SELECT seq FROM protected_idle_view WHERE box=? AND grant_id=? AND seq=? AND expires>${dbNow} AND ${active}`).bind(r.box,g.grant_id,seq,...b).first();must(final?.seq===seq);
  return {wire,proof}
 }
}
