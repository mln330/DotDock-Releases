// Local synthetic commissioning increment: durable exact event reservation.
// No subscription routes, external callback, event secret or account content yet.
// The arm row must only be written by the future genuine verified subscribe flow.
const active="EXISTS(SELECT 1 FROM pairing WHERE pair_id=? AND owner_scope=? AND phase='active')";
const armed="EXISTS(SELECT 1 FROM paired_event_arm WHERE scope=? AND owner_scope=? AND box=? AND state='armed' AND verified_ms<=? AND expires>?)";
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const random=()=>Array.from(crypto.getRandomValues(new Uint8Array(16)),x=>x.toString(16).padStart(2,'0')).join('');
export function pairedEventMode(env){return env.DD_PAIR_EVENT_MODE==='synthetic_one_request';}
export async function insertPairedEventRequest(env,c,k,requestId,sample,now,expires){
 if(!pairedEventMode(env)||c.mode!=='synthetic'||env.DD_PAIR_MODE!=='synthetic'||!hex(c.scope,32)||!hex(k.box,32)||!hex(k.ownerScope,64)||k.ownerScope!==c.owner||!hex(requestId,32)||![1,2].includes(sample)||!Number.isSafeInteger(now)||!Number.isSafeInteger(expires)||expires<=now||expires>Math.min(now+120000,c.expires))throw Error('denied');
 const armArgs=[c.scope,k.ownerScope,k.box,now,now],activeArgs=[k.box,k.ownerScope];
 const insert=env.DB.prepare(`INSERT INTO request(box,request_id,sample,expires,state) SELECT ?,?,?,?,'pending' WHERE ${active} AND ${armed} ON CONFLICT(box) DO UPDATE SET request_id=excluded.request_id,sample=excluded.sample,expires=excluded.expires,state='pending' WHERE (request.expires<=? OR request.state='complete') AND ${active} AND ${armed}`).bind(k.box,requestId,sample,expires,...activeArgs,...armArgs,now,...activeArgs,...armArgs);
 const eventId='evt_'+random();
 const queue=env.DB.prepare(`INSERT INTO paired_event_outbox(scope,owner_scope,box,request_id,event_id,created_ms,expires,state) SELECT ?,?,?,?,?,?,MIN(?,expires),'pending' FROM paired_event_arm WHERE scope=? AND owner_scope=? AND box=? AND state='armed' AND verified_ms<=? AND expires>? AND ${active} AND EXISTS(SELECT 1 FROM request WHERE box=? AND request_id=? AND state='pending' AND expires>?)`).bind(c.scope,k.ownerScope,k.box,requestId,eventId,now,expires,...armArgs,...activeArgs,k.box,requestId,now);
 const consume=env.DB.prepare("UPDATE paired_event_arm SET state='queued' WHERE scope=? AND owner_scope=? AND box=? AND state='armed' AND EXISTS(SELECT 1 FROM paired_event_outbox WHERE scope=? AND owner_scope=? AND box=? AND request_id=? AND event_id=?)").bind(c.scope,k.ownerScope,k.box,c.scope,k.ownerScope,k.box,requestId,eventId);
 // D1 batch is transactional; an existing outbox constraint aborts the
 // entire batch, rather than leaving a request with no event for the Dot.
 const result=await env.DB.batch([insert,queue,consume]);
 const n=result.map(x=>x.meta?.changes);
 if(n.every(x=>x===1))return {meta:{changes:1}};
 if(n.every(x=>x===0))return {meta:{changes:0}};
 throw Error('event transaction invariant');
}
