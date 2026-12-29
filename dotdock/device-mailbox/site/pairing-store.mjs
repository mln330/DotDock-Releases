// D1 internal service. No public routes; verified owner scope required by caller.
import {beginOwnerPairing,confirmOwner,confirmDevice,finishPairing} from './pairing-crypto.mjs';
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
const hx=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
const aad=(box,owner)=>E.encode(JSON.stringify(['dotdock/pairing/active/v1',box,owner]));
async function key(wrap){if(!hex(wrap,64))throw Error('denied');return crypto.subtle.importKey('raw',bytes(wrap),'AES-GCM',false,['encrypt','decrypt']);}
async function sealActive(x,wrap){const iv=crypto.getRandomValues(new Uint8Array(12));const c=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad(x.box,x.ownerScope)},await key(wrap),E.encode(JSON.stringify(x)));return JSON.stringify([hx(iv),hx(c)]);}
async function openActive(row,wrap){const x=JSON.parse(row.sealed);if(!Array.isArray(x)||x.length!==2||!hex(x[0],24)||typeof x[1]!=='string'||x[1].length>2048||x[1].length%2||!hex(x[1],x[1].length))throw Error('denied');const raw=await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(x[0]),additionalData:aad(row.pair_id,row.owner_scope)},await key(wrap),bytes(x[1]));const result=JSON.parse(D.decode(raw));if(result.box!==row.pair_id||result.ownerScope!==row.owner_scope||!hex(result.reader,64)||!hex(result.writer,64)||!hex(result.status,64))throw Error('denied');return result;}
class PairingStore {
 constructor(db,wrap){if(!hex(wrap,64))throw Error('denied');this.db=db;this.wrap=wrap;}
 async begin(offer,owner,now=Date.now()){
  // One pending offer per owner; cap active registrations. Expired pending
  // rows are revoked with no retained secret before admitting new offers.
  await this.db.prepare("UPDATE pairing SET phase='revoked',sealed='',public_response='',revision=revision+1 WHERE phase='pending' AND expires<=?").bind(now).run();
  const {response,ownerCode,pending}=await beginOwnerPairing(offer,owner,this.wrap,now);
  const r=await this.db.prepare("INSERT OR IGNORE INTO pairing(pair_id,owner_scope,expires,revision,phase,sealed,public_response) SELECT ?,?,?,1,'pending',?,? WHERE NOT EXISTS(SELECT 1 FROM pairing WHERE owner_scope=? AND phase='pending' AND expires>?) AND (SELECT COUNT(*) FROM pairing WHERE owner_scope=? AND phase='active')<8").bind(offer.pairId,owner,offer.expires,JSON.stringify(pending),JSON.stringify(response),owner,now,owner).run();
  if(r.meta.changes!==1)throw Error('denied');return {response,ownerCode};
 }
 async row(id){if(!hex(id,32))throw Error('denied');const r=await this.db.prepare('SELECT pair_id,owner_scope,expires,revision,phase,sealed,public_response FROM pairing WHERE pair_id=?').bind(id).first();if(!r)throw Error('denied');return r;}
 async update(r,pending,now){
  let phase='pending',sealed=JSON.stringify(pending);
  try{const active=await finishPairing(pending,r.owner_scope,this.wrap,now);phase='active';sealed=await sealActive(active,this.wrap);}catch(e){if(e?.message!=='denied')throw e;}
  const x=await this.db.prepare('UPDATE pairing SET phase=?,sealed=?,public_response=CASE WHEN ?=\'active\' THEN \'\' ELSE public_response END,revision=revision+1 WHERE pair_id=? AND revision=? AND owner_scope=? AND phase=\'pending\' AND expires>?').bind(phase,sealed,phase,r.pair_id,r.revision,r.owner_scope,now).run();
  if(x.meta.changes!==1)throw Error('denied');return {phase};
 }
 async ownerAccept(id,owner,code,now=Date.now()){
  const r=await this.row(id);if(r.phase!=='pending'||r.owner_scope!==owner||r.expires<=now)throw Error('denied');let p;
  try{p=await confirmOwner(JSON.parse(r.sealed),owner,code,this.wrap,now);}catch{ // one failed owner attempt invalidates the exact offer, fail closed
   await this.db.prepare("UPDATE pairing SET phase='revoked',sealed='',public_response='',revision=revision+1 WHERE pair_id=? AND owner_scope=? AND revision=? AND phase='pending'").bind(id,owner,r.revision).run();throw Error('denied');}
  return this.update(r,p,now);
 }
 async deviceAccept(id,proof,now=Date.now()){
  const r=await this.row(id);if(r.phase!=='pending'||r.expires<=now)throw Error('denied');
  const p=await confirmDevice(JSON.parse(r.sealed),proof,this.wrap,now);return this.update(r,p,now);
 }
 async publicResponse(id,now=Date.now()){const r=await this.row(id);if(r.phase!=='pending'||r.expires<=now||!r.public_response)throw Error('denied');return JSON.parse(r.public_response);}
 async activeForOwner(id,owner){const r=await this.row(id);if(r.phase!=='active'||r.owner_scope!==owner)throw Error('denied');return openActive(r,this.wrap);}
 async activeForDevice(id){const r=await this.row(id);if(r.phase!=='active')throw Error('denied');return openActive(r,this.wrap); /* internal only: verify device proof BEFORE any disclosure */}
 async revoke(id,owner){const r=await this.db.prepare("UPDATE pairing SET phase='revoked',sealed='',public_response='',revision=revision+1 WHERE pair_id=? AND owner_scope=? AND phase IN ('pending','active')").bind(id,owner).run();if(r.meta.changes!==1)throw Error('denied');return {phase:'revoked'};}
}
export {PairingStore};
