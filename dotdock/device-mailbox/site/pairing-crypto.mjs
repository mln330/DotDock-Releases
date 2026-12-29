// WebCrypto server-side enrollment primitives, matching pairing-ecdh.mjs.
// No routes are enabled here. Use only after the request's owner is authenticated.
// Store encrypted pending state under a separate server-only 256-bit wrapping key.
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
// Enrollment offers last five minutes; this does not extend request TTL.
const PAIR_OFFER_TTL_MS=300000;
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
const bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
const hx=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
const eq=(a,b,n)=>{if(!hex(a,n)||!hex(b,n))return false;let d=0;for(let i=0;i<n;i++)d|=a.charCodeAt(i)^b.charCodeAt(i);return d===0;};
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const sha=async s=>new Uint8Array(await crypto.subtle.digest('SHA-256',E.encode(s)));
const mac=async (key,msg)=>{const k=await crypto.subtle.importKey('raw',key,{name:'HMAC',hash:'SHA-256'},false,['sign']);return new Uint8Array(await crypto.subtle.sign('HMAC',k,E.encode(msg)));};
async function hkdf(secret,salt,info){const k=await crypto.subtle.importKey('raw',secret,'HKDF',false,['deriveBits']);return new Uint8Array(await crypto.subtle.deriveBits({name:'HKDF',hash:'SHA-256',salt,info:E.encode(info)},k,256));}
function offer(q,now){if(!exact(q,['version','pairId','devicePublicKey','expires'])||q.version!==1||!hex(q.pairId,32)||!hex(q.devicePublicKey,130)||!q.devicePublicKey.startsWith('04')||!Number.isSafeInteger(q.expires)||q.expires<=now||q.expires-now>PAIR_OFFER_TTL_MS)throw Error('denied');}
function transcript(q){return JSON.stringify([1,q.pairId,q.devicePublicKey,q.serverPublicKey,q.ownerScope,q.expires]);}
function stateAad(id,owner,expiry){return E.encode(JSON.stringify(['dotdock/pairing/pending/v1',id,owner,expiry]));}
async function wrapping(key){if(!hex(key,64))throw Error('denied');return crypto.subtle.importKey('raw',bytes(key),'AES-GCM',false,['encrypt','decrypt']);}
async function sealPending(s,wrap){const key=await wrapping(wrap),iv=crypto.getRandomValues(new Uint8Array(12));const c=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:stateAad(s.pairId,s.ownerScope,s.expires)},key,E.encode(JSON.stringify(s)));return {pairId:s.pairId,ownerScope:s.ownerScope,expires:s.expires,iv:hx(iv),cipher:hx(c)};}
async function openPending(p,wrap,owner,now){if(!exact(p,['pairId','ownerScope','expires','iv','cipher'])||!hex(p.pairId,32)||!hex(owner,64)||!eq(p.ownerScope,owner,64)||!Number.isSafeInteger(p.expires)||p.expires<=now||p.expires-now>PAIR_OFFER_TTL_MS||!hex(p.iv,24)||typeof p.cipher!=='string'||p.cipher.length>4096||p.cipher.length<32||p.cipher.length%2||!hex(p.cipher,p.cipher.length))throw Error('denied');const k=await wrapping(wrap),raw=await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(p.iv),additionalData:stateAad(p.pairId,p.ownerScope,p.expires)},k,bytes(p.cipher));const s=JSON.parse(D.decode(raw));if(s.pairId!==p.pairId||s.ownerScope!==owner||s.expires!==p.expires||!hex(s.transcriptHash,64)||!hex(s.reader,64)||!hex(s.writer,64)||!hex(s.status,64)||!/^[0-9]{6}$/.test(s.sas)||typeof s.ownerConfirmed!=='boolean'||typeof s.deviceConfirmed!=='boolean')throw Error('denied');return s;}
async function beginOwnerPairing(qr,owner,wrap,now=Date.now()){
 offer(qr,now);if(!hex(owner,64))throw Error('denied');
 const peer=await crypto.subtle.importKey('raw',bytes(qr.devicePublicKey),{name:'ECDH',namedCurve:'P-256'},false,[]);
 const pair=await crypto.subtle.generateKey({name:'ECDH',namedCurve:'P-256'},false,['deriveBits']);
 const serverPublicKey=hx(await crypto.subtle.exportKey('raw',pair.publicKey));
 const response={version:1,pairId:qr.pairId,devicePublicKey:qr.devicePublicKey,serverPublicKey,ownerScope:owner,expires:qr.expires};
 const t=transcript(response),salt=await sha(t),shared=new Uint8Array(await crypto.subtle.deriveBits({name:'ECDH',public:peer},pair.privateKey,256));
 let seed,sasKey;
 try{seed=await hkdf(shared,salt,'dotdock/pairing/seed/v1');sasKey=await hkdf(shared,salt,'dotdock/pairing/sas/v1');const m=await mac(sasKey,t),sas=String(new DataView(m.buffer,m.byteOffset,m.byteLength).getUint32(0)%1000000).padStart(6,'0');const make=p=>hkdf(seed,bytes(qr.pairId),'dotdock/device-mailbox/v1/'+p);const s={pairId:qr.pairId,ownerScope:owner,expires:qr.expires,transcriptHash:hx(salt),sas,reader:hx(await make('relay-reading')),writer:hx(await make('relay-writing')),status:hx(await make('status-encryption')),ownerConfirmed:false,deviceConfirmed:false};return {response,ownerCode:sas,pending:await sealPending(s,wrap)};}finally{shared.fill(0);seed?.fill(0);sasKey?.fill(0);}
}
const proofText=(id,hash,code)=>JSON.stringify(['dotdock/pairing/device-confirm/v1',id,hash,code]);
async function deviceConfirmationProof(reader,pairId,hash,code){if(!hex(reader,64)||!hex(pairId,32)||!hex(hash,64)||!/^[0-9]{6}$/.test(code))throw Error('denied');return hx(await mac(bytes(reader),proofText(pairId,hash,code)));}
async function confirmOwner(p,owner,code,wrap,now=Date.now()){
 // Route must authenticate owner beforehand; one-shot CAS and rate-limit are mandatory.
 const s=await openPending(p,wrap,owner,now);if(s.ownerConfirmed||!/^[0-9]{6}$/.test(code)||code!==s.sas)throw Error('denied');s.ownerConfirmed=true;return sealPending(s,wrap);
}
async function confirmDevice(p,proof,wrap,now=Date.now()){
 const s=await openPending(p,wrap,p.ownerScope,now);if(s.deviceConfirmed||!eq(proof,await deviceConfirmationProof(s.reader,s.pairId,s.transcriptHash,s.sas),64))throw Error('denied');s.deviceConfirmed=true;return sealPending(s,wrap);
}
async function finishPairing(p,owner,wrap,now=Date.now()){
 // Caller atomically consumes pending row and inserts only this owner's device.
 const s=await openPending(p,wrap,owner,now);if(!s.ownerConfirmed||!s.deviceConfirmed)throw Error('denied');return {box:s.pairId,ownerScope:s.ownerScope,reader:s.reader,writer:s.writer,status:s.status};
}
export {beginOwnerPairing,deviceConfirmationProof,confirmOwner,confirmDevice,finishPairing};
