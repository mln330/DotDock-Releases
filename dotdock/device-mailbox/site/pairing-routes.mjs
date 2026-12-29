// Synthetic-only enrollment route adapter. No model calls on device polling.
// Worker must authenticate the owner before calling pairingMcp and restrict the
// exact Site origin. Do not turn on until provider identity/rate gates pass.
import {PairingStore} from './pairing-store.mjs';
const E=new TextEncoder(),hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s),exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16));
const hx=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
function equal(a,b){if(!hex(a,64)||!hex(b,64))return false;let q=0;for(let i=0;i<64;i++)q|=a.charCodeAt(i)^b.charCodeAt(i);return q===0;}
export function pairingEnabled(env,c){return c.mode==='synthetic'&&env.DD_PAIR_MODE==='synthetic'&&hex(env.DD_PAIR_WRAP,64);}
export const pairingTools=[
 {name:'begin_synthetic_pairing',description:'Start short-lived synthetic pairing for the exact public QR offer. Show both matching codes to the owner; do not confirm automatically.',inputSchema:{type:'object',properties:{offer:{type:'object',properties:{version:{type:'integer',enum:[1]},pairId:{type:'string'},devicePublicKey:{type:'string'},expires:{type:'integer'}},required:['version','pairId','devicePublicKey','expires'],additionalProperties:false}},required:['offer'],additionalProperties:false}},
 {name:'confirm_synthetic_pairing',description:'Accept only after the actual owner compares the device and owner codes and explicitly confirms. No real account data.',inputSchema:{type:'object',properties:{pair_id:{type:'string'},code:{type:'string'}},required:['pair_id','code'],additionalProperties:false}},
 {name:'revoke_synthetic_pairing',description:'Revoke one exact test pairing and erase its server-wrapped device secrets.',inputSchema:{type:'object',properties:{pair_id:{type:'string'}},required:['pair_id'],additionalProperties:false}}
];
export async function pairingMcp(env,c,owner,name,a,now){
 if(!pairingEnabled(env,c)||!hex(owner,64)||!equal(owner,c.owner))throw Error('denied');const s=new PairingStore(env.DB,env.DD_PAIR_WRAP);
 if(name==='begin_synthetic_pairing'&&exact(a,['offer'])){if(a.offer?.expires>c.expires)throw Error('denied');const p=await s.begin(a.offer,owner,now);return {pair_id:p.response.pairId,compare_code:p.ownerCode,expires:p.response.expires};}
 if(name==='confirm_synthetic_pairing'&&exact(a,['pair_id','code'])&&hex(a.pair_id,32)&&typeof a.code==='string')return s.ownerAccept(a.pair_id,owner,a.code,now);
 if(name==='revoke_synthetic_pairing'&&exact(a,['pair_id'])&&hex(a.pair_id,32))return s.revoke(a.pair_id,owner);
 throw Error('denied');
}
async function phaseProof(reader,id,ts,nonce){const k=await crypto.subtle.importKey('raw',bytes(reader),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(JSON.stringify(['dotdock/pairing/phase/v1',id,ts,nonce]))));}
export async function pairingDevice(env,c,path,a,now){if(!pairingEnabled(env,c))throw Error('denied');const s=new PairingStore(env.DB,env.DD_PAIR_WRAP);
 if(path==='/device/pair/response'&&exact(a,['pair_id'])&&hex(a.pair_id,32))return s.publicResponse(a.pair_id,now); // public ECDH transcript only, no SAS or secrets
 if(path==='/device/pair/confirm'&&exact(a,['pair_id','proof'])&&hex(a.pair_id,32)&&hex(a.proof,64))return s.deviceAccept(a.pair_id,a.proof,now);
 if(path==='/device/pair/state'&&exact(a,['pair_id','ts','nonce','proof'])&&hex(a.pair_id,32)&&Number.isSafeInteger(a.ts)&&Math.abs(now-a.ts)<=30000&&hex(a.nonce,32)&&hex(a.proof,64)){
  const k=await s.activeForDevice(a.pair_id);if(!equal(k.ownerScope,c.owner)||!equal(a.proof,await phaseProof(k.reader,a.pair_id,a.ts,a.nonce)))throw Error('denied');return {phase:'active'};
 }
 throw Error('denied');
}
export {phaseProof};
