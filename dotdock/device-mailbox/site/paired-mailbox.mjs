// Paired synthetic mailbox: same bounded wire protocol as the verified legacy
// physical test, but keys are derived on the device and enrolled per box.
// No account data or arbitrary requests. Only the authenticated owner chooses
// a fixed reply for the exact active box/request pair.
import {PairingStore} from './pairing-store.mjs';
import {pairedEventMode,insertPairedEventRequest} from './paired-event-outbox.mjs';
const E=new TextEncoder(),TTL=120000,SKEW=30000;
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s),bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16)),hx=b=>Array.from(new Uint8Array(b),x=>x.toString(16).padStart(2,'0')).join('');
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const sha=async s=>hx(await crypto.subtle.digest('SHA-256',E.encode(s)));
function equal(a,b){if(!hex(a,64)||!hex(b,64))return false;let q=0;for(let i=0;i<64;i++)q|=a.charCodeAt(i)^b.charCodeAt(i);return q===0;}
async function sign(key,text){const k=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['sign']);return hx(await crypto.subtle.sign('HMAC',k,E.encode(text)));}
const rows=[{version:2,view_id:'qa-view-a',title:'Secure device test A',nodes:[{type:'hero',icon:'check',label:'Paired transport',value:'A',detail:'No account data'}]},{version:2,view_id:'qa-view-b',title:'Secure device test B',nodes:[{type:'hero',icon:'check',label:'Paired transport',value:'B',detail:'Different verified frame'}]}];
async function seal(key,box,seq,now,expires,raw){const iv=crypto.getRandomValues(new Uint8Array(12)),aad=JSON.stringify([1,box,seq,now,expires]),k=await crypto.subtle.importKey('raw',bytes(key),'AES-GCM',false,['encrypt']);const c=new Uint8Array(await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:E.encode(aad),tagLength:128},k,E.encode(raw)));return JSON.stringify([1,box,seq,now,expires,hx(iv),hx(c.slice(0,-16)),hx(c.slice(-16))]);}
const guard="EXISTS(SELECT 1 FROM pairing WHERE pair_id=? AND owner_scope=? AND phase='active')";
const schema=(properties,required)=>({type:'object',properties,required,additionalProperties:false});
const box={type:'string'},rid={type:'string'};
export const pairedTools=[
 {name:'get_paired_synthetic_receipt',description:'Read only the selected active synthetic pairing mailbox sequence and digest.',inputSchema:schema({box},['box'])},
 {name:'claim_paired_synthetic_request',description:'Claim only the exact active paired box/request ID. Fixed synthetic sample, no account data or arbitrary prompt.',inputSchema:schema({box,request_id:rid},['box','request_id'])},
 {name:'publish_paired_synthetic_reply',description:'Publish the fixed synthetic reply for the exact claimed active paired device request, never private data.',inputSchema:schema({box,request_id:rid},['box','request_id'])}
];
async function enrolled(env,c,id,owner){if(!hex(id,32))throw Error('denied');const p=new PairingStore(env.DB,env.DD_PAIR_WRAP);const k=owner?await p.activeForOwner(id,owner):await p.activeForDevice(id);if(!equal(k.ownerScope,c.owner))throw Error('denied');return k;}
async function nonce(env,k,a,now){
 await env.DB.prepare('DELETE FROM nonce WHERE box=? AND expires<=?').bind(k.box,now).run();
 const add=await env.DB.prepare(`INSERT OR IGNORE INTO nonce(box,nonce,expires) SELECT ?,?,? WHERE (SELECT COUNT(*) FROM nonce WHERE box=?)<64 AND ${guard}`).bind(k.box,a.nonce,now+2*SKEW,k.box,k.box,k.ownerScope).run();
 if(add.meta.changes!==1)throw Error('denied');
}
export async function pairedDevice(env,c,path,a,now){
 const request=path==='/device/request';
 if((!request&&path!=='/device/read')||!exact(a,request?['box','ts','nonce','proof','sample']:['box','ts','nonce','proof'])||!hex(a.box,32)||!Number.isSafeInteger(a.ts)||Math.abs(now-a.ts)>SKEW||!hex(a.nonce,32)||!hex(a.proof,64)||(request&&![1,2].includes(a.sample)))throw Error('denied');
 const k=await enrolled(env,c,a.box);const text=(request?'request':'read')+'\n'+a.box+'\n'+a.ts+'\n'+a.nonce+(request?'\n'+a.sample:'');
 if(!equal(a.proof,await sign(k.reader,text)))throw Error('denied');
 await nonce(env,k,a,now);
 if(request){const requestId=hx(crypto.getRandomValues(new Uint8Array(16)));
  const changed=pairedEventMode(env)?await insertPairedEventRequest(env,c,k,requestId,a.sample,now,Math.min(now+TTL,c.expires)):await env.DB.prepare(`INSERT INTO request(box,request_id,sample,expires,state) SELECT ?,?,?,?,'pending' WHERE ${guard} ON CONFLICT(box) DO UPDATE SET request_id=excluded.request_id,sample=excluded.sample,expires=excluded.expires,state='pending' WHERE (request.expires<=? OR request.state='complete') AND ${guard}`).bind(k.box,requestId,a.sample,Math.min(now+TTL,c.expires),k.box,k.ownerScope,now,k.box,k.ownerScope).run();
  if(changed.meta.changes!==1)throw Error('denied');return {status:202,value:{state:'pending',request_id:requestId}};
 }
 const row=await env.DB.prepare(`SELECT seq,expires,wire FROM mailbox WHERE box=? AND ${guard}`).bind(k.box,k.box,k.ownerScope).first();
 if(!row||row.expires<=now)return {status:404,value:{state:'empty'}};return {status:200,wire:row.wire};
}
export async function pairedOwner(env,c,owner,name,a,now){
 if(!equal(owner,c.owner))throw Error('denied');const read=name==='get_paired_synthetic_receipt';if(!exact(a,read?['box']:['box','request_id'])||!hex(a.box,32)||(!read&&!hex(a.request_id,32)))throw Error('denied');
 const k=await enrolled(env,c,a.box,owner);
 if(read){const row=await env.DB.prepare(`SELECT seq,expires,wire FROM mailbox WHERE box=? AND ${guard}`).bind(k.box,k.box,owner).first();return row&&row.expires>now?{state:'ready',seq:row.seq,digest:await sha(row.wire)}:{state:'empty'};}
 if(!['claim_paired_synthetic_request','publish_paired_synthetic_reply'].includes(name))throw Error('denied');
 const row=await env.DB.prepare(`SELECT request_id,sample,expires,state FROM request WHERE box=? AND request_id=? AND ${guard}`).bind(k.box,a.request_id,k.box,owner).first();
 if(!row||row.expires<=now||![1,2].includes(row.sample))throw Error('denied');
 if(pairedEventMode(env)){const o=await env.DB.prepare(`SELECT request_id FROM paired_event_outbox WHERE scope=? AND owner_scope=? AND box=? AND request_id=? AND expires>? AND state IN('leased','delivered') AND ${guard}`).bind(c.scope,owner,k.box,a.request_id,now,k.box,owner).first();if(!o)throw Error('denied');}
 if(name==='claim_paired_synthetic_request'){
  const eventGuard=pairedEventMode(env)?" AND EXISTS(SELECT 1 FROM paired_event_outbox WHERE scope=? AND owner_scope=? AND box=? AND request_id=? AND expires>? AND state IN('leased','delivered'))":'';const eventArgs=pairedEventMode(env)?[c.scope,owner,k.box,a.request_id,now]:[];
  const change=await env.DB.prepare(`UPDATE request SET state='claimed' WHERE box=? AND request_id=? AND state='pending' AND expires>? AND ${guard}${eventGuard}`).bind(k.box,a.request_id,now,k.box,owner,...eventArgs).run();if(change.meta.changes!==1)throw Error('denied');return {box:k.box,request_id:a.request_id,sample:row.sample,question:row.sample===1?'Synthetic paired test A.':'Synthetic paired test B.'};
 }
 const eventGuard=pairedEventMode(env)?" AND EXISTS(SELECT 1 FROM paired_event_outbox WHERE scope=? AND owner_scope=? AND box=? AND request_id=? AND expires>? AND state IN('leased','delivered'))":'';const eventArgs=pairedEventMode(env)?[c.scope,owner,k.box,a.request_id,now]:[];
 const reserved=await env.DB.prepare(`UPDATE request SET state='publishing' WHERE box=? AND request_id=? AND state='claimed' AND expires>? AND ${guard}${eventGuard}`).bind(k.box,a.request_id,now,k.box,owner,...eventArgs).run();if(reserved.meta.changes!==1)throw Error('denied');
 const old=await env.DB.prepare(`SELECT seq FROM mailbox WHERE box=? AND ${guard}`).bind(k.box,k.box,owner).first(),seq=(old?.seq??0)+1;if(!Number.isSafeInteger(seq)||seq>100)throw Error('denied');
 const expires=Math.min(now+TTL,c.expires),wire=await seal(k.status,k.box,seq,now,expires,JSON.stringify({...rows[row.sample-1],view_id:'qa-'+a.request_id}));
 // Recheck active registration at write time. A simultaneous revoke can never
 // authorize a new mailbox write or a new subsequent read. No plaintext stored.
 const changed=await env.DB.prepare(`INSERT INTO mailbox(box,seq,expires,wire) SELECT ?,?,?,? WHERE ${guard} AND EXISTS(SELECT 1 FROM request WHERE box=? AND request_id=? AND state='publishing' AND expires>?)${eventGuard} ON CONFLICT(box) DO UPDATE SET seq=excluded.seq,expires=excluded.expires,wire=excluded.wire WHERE mailbox.seq=? AND ${guard}`).bind(k.box,seq,expires,wire,k.box,owner,k.box,a.request_id,now,...eventArgs,seq-1,k.box,owner).run();if(changed.meta.changes!==1)throw Error('denied');
 const done=await env.DB.prepare(`UPDATE request SET state='complete' WHERE box=? AND request_id=? AND state='publishing' AND ${guard}`).bind(k.box,a.request_id,k.box,owner).run();if(done.meta.changes!==1)throw Error('denied');
 return {state:'ready',box:k.box,seq,expires,digest:await sha(wire),request_id:a.request_id};
}
