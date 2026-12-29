// Reference state machine; no transport, credentials, account side effects, or real owner data.
// Principal is supplied BY verified service gateway, never from request JSON.
// Production must replace this in-memory registry with owner-scoped atomic durable storage.
import { randomUUID } from "node:crypto";
const identifier = x => typeof x === "string" && /^[A-Za-z0-9_-]{1,80}$/.test(x);
const text = (x,n) => typeof x === "string" && x.trim()===x && x.length>0 &&
  Buffer.byteLength(x)<=n && !/[\p{Cc}\p{Cf}]|https?:|www\.|[<>]/u.test(x);
const fields = (x,k) => x && typeof x==="object" && !Array.isArray(x) &&
  Object.keys(x).sort().join(",")===k.slice().sort().join(",");
export class DecisionRegistry {
  #rows=new Map();
  #key(owner,itemId) {return JSON.stringify([owner,itemId]);}
  publish(owner, request, now) {
    if(!identifier(owner) || !fields(request,["itemId","kind","question","options","ttlMs"]) ||
      !identifier(request.itemId)||!["blocker","action"].includes(request.kind) ||
      !text(request.question,200)||!Array.isArray(request.options)||request.options.length<2||
      request.options.length>4||request.options.some(x=>!fields(x,["id","label"])||
      !identifier(x.id)||!text(x.label,48))||new Set(request.options.map(x=>x.id)).size!==request.options.length||
      new Set(request.options.map(x=>x.label.toLowerCase())).size!==request.options.length||
      !Number.isSafeInteger(now)||!Number.isSafeInteger(request.ttlMs)||request.ttlMs<60000||request.ttlMs>86400000) throw Error("invalid decision");
    const key=this.#key(owner,request.itemId), prior=this.#rows.get(key);
    // An unchanged snapshot cannot supersede a queued answer, clear an acknowledgement, or bump a revision.
    const semantic=JSON.stringify([request.kind,request.question,request.options]);
    if(prior && prior.semantic===semantic && prior.expires>now) return this.view(owner,request.itemId,now);
    const row={itemId:request.itemId,kind:request.kind,question:request.question,options:structuredClone(request.options),revision:randomUUID(),expires:now+request.ttlMs,state:"open",semantic};
    this.#rows.set(key,row);return this.view(owner,request.itemId,now);
  }
  view(owner,itemId,now) {
    const row=this.#rows.get(this.#key(owner,itemId));if(!row||row.expires<=now)return null;
    const {semantic, ...view}=row;return structuredClone(view);
  }
  submit(owner, selection, now) {
    if(!identifier(owner)||!fields(selection,["itemId","revision","optionId"])||
      !identifier(selection.itemId)||!identifier(selection.revision)||!identifier(selection.optionId))return {state:"denied"};
    const row=this.#rows.get(this.#key(owner,selection.itemId));
    if(!row||row.expires<=now||row.revision!==selection.revision||!row.options.some(o=>o.id===selection.optionId))return {state:"denied"};
    if(row.state!=="open")return row.optionId===selection.optionId?{state:row.state,receipt:row.receipt}:{state:"denied"};
    row.state="queued";row.optionId=selection.optionId;row.receipt=randomUUID();
    return {state:row.state,receipt:row.receipt};
  }
  // Called only during an already-authorized Dot run, not a client route.
  claim(owner,itemId,now) {
    const row=this.#rows.get(this.#key(owner,itemId));
    if(!row||row.expires<=now||row.state!=="queued")return null;
    row.state="reviewing";return {itemId,revision:row.revision,optionId:row.optionId,receipt:row.receipt};
  }
  // ACK means the preference was received and reviewed, NOT action authorization or completion.
  acknowledge(owner, claim, now) {
    const row=this.#rows.get(this.#key(owner,claim.itemId));
    if(!row||row.expires<=now||row.state!=="reviewing"||row.revision!==claim.revision||row.receipt!==claim.receipt||row.optionId!==claim.optionId)return false;
    row.state="received";return true;
  }
}
