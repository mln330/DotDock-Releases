// Native protected gateway candidate only. No public commissioning deployment.
// Consent and protected hardware verification are independent server-side checks.
// The host must not derive either from client headers, UI flags, or a bare claim.
import {DurableD1,openKeys} from './durable-d1.mjs';
import {validOwnerStatus} from './owner-status.mjs';
const E=new TextEncoder(),hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16)),rid=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const must=v=>{if(!v)throw Error('denied')}, safe=t=>Number.isSafeInteger(t)&&t>0;
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const eq=(a,b)=>{if(!hex(a,64)||!hex(b,64))return false;let m=0;for(let i=0;i<64;i++)m|=a.charCodeAt(i)^b.charCodeAt(i);return m===0};
const SK=30000,TTL=7200000;
export const WorkScope='dotdock-project-work-only-v1';
export function projectPrefixes(p){
 if(!Array.isArray(p)||p.length<1||p.length>2||new Set(p).size!==p.length)return null;
 if(p.some(x=>typeof x!=='string'||x.length<1||x.length>48||x.trim()!==x||!(/^[A-Za-z0-9][A-Za-z0-9 ._-]*$/).test(x)))return null;
 return [...p].sort();
}
export async function consentPolicyDigest(receipt,projects){
 const p=projectPrefixes(projects);must(receipt&&hex(receipt.digest,64)&&p);
 return hx(await crypto.subtle.digest('SHA-256',E.encode(JSON.stringify([receipt.digest,...p]))));
}
export function validWorkOnlyStatus(s,prefixes){
 const p=projectPrefixes(prefixes);if(!p)return false;
 const project=x=>typeof x?.title==='string'&&p.some(v=>x.title===v||x.title.startsWith(v+' '));
 return validOwnerStatus(s)&&s.reminders===null&&s.actions===null&&s.usage===null
  &&(s.work===null||s.work.length<=3&&s.work.every(project))
  &&(!('completed'in s)||s.completed===null||s.completed.length<=1&&s.completed.every(project))
  &&(s.reports===null||s.reports.length<=1&&s.reports.every(x=>project(x)||x.title==='Project status'));
}
async function mac(key,text){const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(text)))}
async function encode(keys,seq,status,now,expires=now+TTL){
 const meta=[1,keys.box,seq,now,expires],iv=crypto.getRandomValues(new Uint8Array(12));
 const aes=await crypto.subtle.importKey('raw',bytes(keys.status),'AES-GCM',false,['encrypt']);
 const raw=E.encode(JSON.stringify(status));
 try{const c=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:E.encode(JSON.stringify(meta)),tagLength:128},aes,raw));return JSON.stringify([...meta,hx(iv),hx(c.slice(0,-16)),hx(c.slice(-16))])}finally{raw.fill(0)}
}
const active="EXISTS(SELECT 1 FROM durable_link l JOIN protected_work_grant g ON g.box=l.box AND g.owner=l.owner AND g.revision=l.revision WHERE l.box=? AND l.owner=? AND l.revision=? AND l.phase='active' AND g.grant_id=? AND g.state='active')";
export class WorkChannel {
 constructor({db,wrap,authorizeConsent,verifyProtectedHardware,authorizePublisher}){
  must(typeof authorizeConsent==='function'&&typeof verifyProtectedHardware==='function'&&typeof authorizePublisher==='function');
  this.db=db;this.wrap=wrap;this.link=new DurableD1(db,wrap);this.consent=authorizeConsent;this.hardware=verifyProtectedHardware;this.publisher=authorizePublisher;
 }
 async grant(principal,box,now=Date.now()){
  must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&safe(now));
  const r=await this.link.row(box);must(r.phase==='active'&&r.owner===principal.owner);
  // Independent host services must return exact signed-in owner, hardware box
  // and pairing revision. Digests are opaque receipts, not secrets or payloads.
  const q={principal,owner:r.owner,box:r.box,revision:r.revision,scope:WorkScope};
  const c=await this.consent(q),h=await this.hardware(q);
  const bound=x=>x?.verified===true&&x.owner===r.owner&&x.box===r.box&&x.revision===r.revision&&hex(x.digest,64);
  must(bound(c)&&c.scope===q.scope&&bound(h)&&h.protectedStorage===true&&h.privateDisplay===true);
  const projects=projectPrefixes(c.projects);must(projects);const digest=await consentPolicyDigest(c,projects);
  const id=rid();
  const x=await this.db.prepare("INSERT INTO protected_work_grant(box,owner,revision,grant_id,consent_digest,attestation_digest,state,granted_ms,changed_ms) SELECT ?,?,?,?,?,?,'active',?,? WHERE EXISTS(SELECT 1 FROM durable_link WHERE box=? AND owner=? AND revision=? AND phase='active') ON CONFLICT(box) DO NOTHING").bind(box,r.owner,r.revision,id,digest,h.digest,now,now,box,r.owner,r.revision).run();
  must(x.meta.changes===1);return {grant_id:id,scope:q.scope};
 }
 async active(box,requireCurrent=true){
  const r=await this.link.row(box);must(r.phase==='active');
  const g=await this.db.prepare("SELECT grant_id,consent_digest,attestation_digest FROM protected_work_grant WHERE box=? AND owner=? AND revision=? AND state='active'").bind(box,r.owner,r.revision).first();must(g&&hex(g.grant_id,32));
  let projects=null;
  if(requireCurrent){
   const q={owner:r.owner,box:r.box,revision:r.revision,scope:WorkScope};
   const c=await this.consent(q),h=await this.hardware(q),bound=x=>x?.verified===true&&x.owner===r.owner&&x.box===r.box&&x.revision===r.revision;
   must(bound(c)&&c.scope===q.scope&&bound(h)&&eq(h.digest,g.attestation_digest)&&h.protectedStorage===true&&h.privateDisplay===true);
   projects=projectPrefixes(c.projects);must(projects&&eq(await consentPolicyDigest(c,projects),g.consent_digest));
  }return {r,g,projects}
 }
 async publish(principal,box,status,now=Date.now()){
  must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&safe(now));
  const {r,g,projects}=await this.active(box);must(r.owner===principal.owner&&validWorkOnlyStatus(status,projects));
  must(await this.publisher({principal,owner:r.owner,box,revision:r.revision,grant_id:g.grant_id,scope:WorkScope})===true);
  const seq=r.seq+1;must(safe(seq));const wire=await encode(await openKeys(r,this.wrap),seq,status,now),pub=rid();
  const bind=[box,r.owner,r.revision,g.grant_id];
  const out=await this.db.batch([
   this.db.prepare(`UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND seq=? AND ${active}`).bind(seq,pub,box,r.seq,...bind),
   this.db.prepare(`INSERT INTO protected_work_view(box,grant_id,seq,expires,wire) SELECT ?,?,?,?,? WHERE ${active} AND EXISTS(SELECT 1 FROM durable_link WHERE box=? AND seq=? AND publish_id=?) ON CONFLICT(box) DO UPDATE SET grant_id=excluded.grant_id,seq=excluded.seq,expires=excluded.expires,wire=excluded.wire WHERE excluded.seq>protected_work_view.seq`).bind(box,g.grant_id,seq,now+TTL,wire,...bind,box,seq,pub)
  ]);
  must(out[0].meta.changes===1&&out[1].meta.changes===1);return {published:true,seq,expires:now+TTL}
 }
 async read(a,now=Date.now()){
  const restore=exact(a,['box','ts','nonce','proof','restore_after']);
  must((restore||exact(a,['box','ts','nonce','proof']))&&hex(a.box,32)&&hex(a.nonce,32)&&safe(a.ts)&&safe(now)&&Math.abs(now-a.ts)<=SK);
  const {r,g,projects}=await this.active(a.box),k=await openKeys(r,this.wrap);
  if(restore)must(Number.isSafeInteger(a.restore_after)&&a.restore_after>=0&&a.restore_after<=r.seq);
  const message=(restore?'read-restore':'read')+'\n'+a.box+'\n'+a.ts+'\n'+a.nonce+(restore?'\n'+a.restore_after:'');
  must(eq(a.proof,await mac(k.reader,message)));
  const bind=[r.box,r.owner,r.revision,g.grant_id],receipt=rid();
  const out=await this.db.batch([
   this.db.prepare("DELETE FROM durable_nonce WHERE box=? AND until_ms<=?").bind(r.box,now),
   this.db.prepare(`INSERT OR IGNORE INTO durable_nonce(box,nonce,until_ms,receipt_id) SELECT ?,?,?,? WHERE (SELECT COUNT(*) FROM durable_nonce WHERE box=?)<128 AND ${active}`).bind(r.box,a.nonce,Math.max(now,a.ts)+2*SK,receipt,r.box,...bind),
   this.db.prepare(`SELECT wire FROM protected_work_view WHERE box=? AND grant_id=? AND expires>? AND EXISTS(SELECT 1 FROM durable_nonce WHERE box=? AND nonce=? AND receipt_id=?) AND ${active}`).bind(r.box,g.grant_id,now,r.box,a.nonce,receipt,...bind)
  ]);
  must(out[1].meta.changes===1);const wire=out[2].results?.[0]?.wire??null;
  if(!restore||!wire)return wire;
  const f=JSON.parse(wire);must(Array.isArray(f)&&f.length===8&&f[0]===1&&f[1]===a.box&&safe(f[2])&&safe(f[3])&&safe(f[4])&&f[4]>now&&f[4]-f[3]===TTL&&hex(f[5],24)&&hex(f[7],32)&&typeof f[6]==='string'&&f[6].length<=13600&&hex(f[6],f[6].length)&&f[6].length%2===0);
  if(f[2]>a.restore_after)return wire;
  // Reissue only after a fresh authenticated restore request. Preserve
  // original publication time/expiry; never resurrect expired or revoked data.
  const aes=await crypto.subtle.importKey('raw',bytes(k.status),'AES-GCM',false,['decrypt']);
  const raw=new Uint8Array(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(f[5]),additionalData:E.encode(JSON.stringify(f.slice(0,5))),tagLength:128},aes,bytes(f[6]+f[7])));
  let nextWire;const seq=r.seq+1,pub=rid();must(safe(seq));
  try{const status=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(raw));must(validWorkOnlyStatus(status,projects));nextWire=await encode(k,seq,status,f[3],f[4])}finally{raw.fill(0)}
  // Compare-and-swap against both original work snapshot and global sequence:
  // a concurrent publish or voice response wins and the device retries.
  const updated=await this.db.batch([
   this.db.prepare(`UPDATE durable_link SET seq=?,publish_id=? WHERE box=? AND seq=? AND ${active} AND EXISTS(SELECT 1 FROM protected_work_view WHERE box=? AND grant_id=? AND seq=? AND expires>?)`).bind(seq,pub,r.box,r.seq,...bind,r.box,g.grant_id,f[2],now),
   this.db.prepare(`UPDATE protected_work_view SET seq=?,wire=? WHERE box=? AND grant_id=? AND seq=? AND expires>? AND ${active} AND EXISTS(SELECT 1 FROM durable_link WHERE box=? AND seq=? AND publish_id=?)`).bind(seq,nextWire,r.box,g.grant_id,f[2],now,...bind,r.box,seq,pub)
  ]);
  return updated[0].meta.changes===1&&updated[1].meta.changes===1?nextWire:null
 }
 async prune(now=Date.now()){
  must(safe(now));
  const x=await this.db.prepare("DELETE FROM protected_work_view WHERE expires<=? OR NOT EXISTS(SELECT 1 FROM durable_link l JOIN protected_work_grant g ON l.box=g.box AND l.owner=g.owner AND l.revision=g.revision WHERE l.box=protected_work_view.box AND l.phase='active' AND g.state='active' AND g.grant_id=protected_work_view.grant_id)").bind(now).run();
  return x.meta.changes;
 }
 async revoke(principal,box,now=Date.now()){
  must(principal?.verified===true&&hex(principal.owner,64)&&hex(box,32)&&safe(now));
  const {r,g}=await this.active(box,false);must(r.owner===principal.owner);
  const out=await this.db.batch([
   this.db.prepare("UPDATE protected_work_grant SET state='revoked',changed_ms=? WHERE box=? AND owner=? AND revision=? AND grant_id=? AND state='active' RETURNING box").bind(now,box,r.owner,r.revision,g.grant_id),
   this.db.prepare("DELETE FROM protected_work_view WHERE box=? AND grant_id=? AND EXISTS(SELECT 1 FROM protected_work_grant WHERE box=? AND owner=? AND grant_id=? AND state='revoked')").bind(box,g.grant_id,box,r.owner,g.grant_id)
  ]);must(out[0].results?.length===1&&out[0].results[0].box===box);return {revoked:true}
 }
}
