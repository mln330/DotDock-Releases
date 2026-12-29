// Offline reference only. No network, account IDs, provider tokens or live data.
// The relay receives auth keys but never the device status-encryption key.
import { hkdfSync, createHmac, createHash, createCipheriv, createDecipheriv, randomBytes, timingSafeEqual } from 'node:crypto';
const MAX=6800,MAX_TTL=9000000,SKEW=30000;
const hex=(x,n)=>typeof x==='string'&&new RegExp('^[0-9a-f]{'+n+'}$').test(x);
const exact=(x,keys)=>x&&typeof x==='object'&&!Array.isArray(x)&&Object.keys(x).sort().join(',')===keys.slice().sort().join(',');
const int=x=>Number.isSafeInteger(x)&&x>=0;
function equal(a,b){return hex(a,64)&&hex(b,64)&&timingSafeEqual(Buffer.from(a,'hex'),Buffer.from(b,'hex'));}
function mac(key,data){return createHmac('sha256',key).update(data).digest('hex');}
function hash(s){return createHash('sha256').update(s).digest('hex');}
function keysFromEnrollment(secret,box){
 if(!Buffer.isBuffer(secret)||secret.length!==32||!hex(box,32))throw Error('invalid enrollment');
 const make=purpose=>Buffer.from(hkdfSync('sha256',secret,Buffer.from(box,'hex'),'dotdock/device-mailbox/v1/'+purpose,32));
 return {box,status:make('status-encryption'),reader:make('relay-reading'),writer:make('relay-writing')};
}
function meta(e){return JSON.stringify([1,e.box,e.seq,e.issued,e.expires]);}
function validEnvelope(e,now){
 return exact(e,['version','box','seq','issued','expires','iv','cipher','tag'])&&e.version===1&&hex(e.box,32)&&int(e.seq)&&e.seq>0&&int(e.issued)&&int(e.expires)&&e.issued<=now+SKEW&&e.expires>now&&e.expires>e.issued&&e.expires-e.issued<=MAX_TTL&&hex(e.iv,24)&&typeof e.cipher==='string'&&e.cipher.length>0&&e.cipher.length<=MAX*2&&e.cipher.length%2===0&&hex(e.cipher,e.cipher.length)&&hex(e.tag,32);
}
function seal(k,seq,issued,expires,raw){
 if(typeof raw!=='string'||Buffer.byteLength(raw)>MAX||!raw.length)throw Error('input bounds');
 const e={version:1,box:k.box,seq,issued,expires,iv:randomBytes(12).toString('hex'),cipher:'00',tag:'0'.repeat(32)};
 if(!validEnvelope(e,issued))throw Error('invalid metadata');
 const c=createCipheriv('aes-256-gcm',k.status,Buffer.from(e.iv,'hex'));c.setAAD(Buffer.from(meta(e)));
 e.cipher=Buffer.concat([c.update(raw,'utf8'),c.final()]).toString('hex');e.tag=c.getAuthTag().toString('hex');return e;
}
function envelopeWire(e){return JSON.stringify([e.version,e.box,e.seq,e.issued,e.expires,e.iv,e.cipher,e.tag]);}
function writeProof(k,e,ts){return mac(k.writer,'write\n'+e.box+'\n'+ts+'\n'+hash(envelopeWire(e)));}
function readProof(k,box,ts,nonce){return mac(k.reader,'read\n'+box+'\n'+ts+'\n'+nonce);}
function open(k,e,now,lastSeq){
 if(!validEnvelope(e,now)||e.box!==k.box||e.seq<=lastSeq)throw Error('invalid or replayed snapshot');
 const c=createDecipheriv('aes-256-gcm',k.status,Buffer.from(e.iv,'hex'));c.setAAD(Buffer.from(meta(e)));c.setAuthTag(Buffer.from(e.tag,'hex'));
 return Buffer.concat([c.update(Buffer.from(e.cipher,'hex')),c.final()]).toString('utf8');
}
// In production registration, update and revoke MUST be owner-admin guarded;
// this fixture represents an already provisioned relay box, not HTTP/API code.
class OpaqueMailbox {
 constructor(box,reader,writer){if(!hex(box,32)||reader.length!==32||writer.length!==32)throw Error('invalid registration');this.box=box;this.reader=Buffer.from(reader);this.writer=Buffer.from(writer);this.seq=0;this.row=null;this.revoked=false;this.nonces=new Map();}
 write(e,ts,proof,now){
  if(this.revoked||!validEnvelope(e,now)||e.box!==this.box||e.seq<=this.seq||!int(ts)||Math.abs(now-ts)>SKEW||!equal(proof,writeProof(this,e,ts)))throw Error('write denied');
  this.seq=e.seq;this.row=Object.freeze({...e});return e.seq;
 }
 read(box,ts,nonce,proof,now){
  if(this.revoked||box!==this.box||!int(ts)||Math.abs(now-ts)>SKEW||!hex(nonce,32)||!equal(proof,readProof(this,box,ts,nonce)))throw Error('read denied');
  for(const [n,t] of this.nonces)if(t<now-SKEW)this.nonces.delete(n);
  if(this.nonces.has(nonce)||this.nonces.size>=128)throw Error('replay or capacity');
  this.nonces.set(nonce,ts+SKEW);
  if(!this.row||this.row.expires<=now){this.row=null;return null;}
  return {...this.row};
 }
 revoke(){this.revoked=true;this.row=null;this.reader.fill(0);this.writer.fill(0);this.nonces.clear();}
}
export {keysFromEnrollment,seal,open,writeProof,readProof,OpaqueMailbox};
