// Same-origin transport. No retry of submission; no arbitrary endpoints.
const hex=x=>typeof x==="string"&&/^[a-f0-9]{32}$/.test(x);
const safeMs=x=>Number.isSafeInteger(x)&&x>0;
const sleep=(ms,signal)=>new Promise((resolve,reject)=>{if(signal.aborted)return reject(Error("cancelled"));let t;const stop=()=>{clearTimeout(t);signal.removeEventListener("abort",stop);reject(Error("cancelled"))};t=setTimeout(()=>{signal.removeEventListener("abort",stop);resolve()},ms);signal.addEventListener("abort",stop,{once:true})});
export function makeLiveTransport({sessionEnd,fetcher=fetch,now=Date.now,wait=sleep,random=()=>Array.from(crypto.getRandomValues(new Uint8Array(16)),b=>b.toString(16).padStart(2,"0")).join("")}){
 if(!safeMs(sessionEnd))throw Error("invalid session");
 const live=()=>now()<sessionEnd;
 async function req(path,body,signal){
  if(!live()||signal?.aborted)throw Error("expired or cancelled");
  const s=AbortSignal.any([AbortSignal.timeout(2500),...(signal?[signal]:[])]);
  const r=await fetcher(path,{method:body===undefined?"GET":"POST",headers:body===undefined?{}:{"content-type":"application/json","x-dotdock-request":"generic-v1"},...(body===undefined?{}:{body:JSON.stringify(body)}),cache:"no-store",credentials:"same-origin",redirect:"error",signal:s});
  if(!r.ok||!live()||s.aborted||r.headers.get("content-type")?.split(";")[0]!=="application/json")throw Error("request failed");
  const rd=r.body.getReader(),bytes=[];let n=0;
  try{while(true){const {done,value}=await rd.read();if(done)break;n+=value.length;if(n>8192||s.aborted)throw Error("oversize");bytes.push(value)}}
  catch(e){void rd.cancel().catch(()=>{});throw e}
  const all=new Uint8Array(n);let offset=0;for(const b of bytes){all.set(b,offset);offset+=b.length}
  if(!live()||s.aborted)throw Error("expired");
  return JSON.parse(new TextDecoder("utf-8",{fatal:true}).decode(all));
 }
 const validNonce=n=>hex(n?.nonce)&&safeMs(n.expires_ms)&&n.expires_ms>now()&&n.expires_ms<=sessionEnd;
 const validState=(s,id,expires)=>s?.request_id===id&&s.session_expires_ms===sessionEnd&&s.expires_ms===expires&&now()<expires&&expires<=sessionEnd;
 let busy=false;
 return async function submitTranscript(text,{signal,generation,source,renderView}){
  if(busy||!live()||signal?.aborted||!["native_voice","typed"].includes(source)||typeof text!=="string"||!text.isWellFormed()||text.trim().length===0||new TextEncoder().encode(text).length>500||/[\p{Cc}\p{Cf}]/u.test(text)||typeof renderView!=="function")return false;
  busy=true;let id=null,expires=null,acked=false;
  try{
   const n=await req("/api/request-nonce",{},signal);if(!validNonce(n))return false;
   const s=await req("/api/requests",{nonce:n.nonce,submission_id:random(),transcript:text,source,consent:true},signal);
   if(!hex(s?.request_id)||!safeMs(s.expires_ms)||!validState(s,s.request_id,s.expires_ms)||s.expires_ms-now()>180000||s.state!=="pending"||s.idempotent!==false)return false;
   id=s.request_id;expires=s.expires_ms;
   while(live()&&now()<expires&&!signal.aborted){
    await wait(1000,signal);
    const x=await req("/api/request-state/"+id,undefined,signal);
    if(!validState(x,id,expires))return false;
    if(x.state==="pending"||x.state==="claimed")continue;
    if(x.state!=="ready"||!x.view||typeof x.view!=="object"||Array.isArray(x.view))return false;
    if(signal.aborted||!live()||now()>=expires||renderView(JSON.stringify(x.view),expires)!==true)return false;
    const nonce=await req("/api/request-nonce",{purpose:"ack",request_id:id},signal);if(!validNonce(nonce))return false;
    const receipt=await req("/api/request-ack",{request_id:id,nonce:nonce.nonce},signal);
    if(receipt?.state!=="acknowledged"||receipt.request_id!==id||receipt.session_expires_ms!==sessionEnd||signal.aborted)return false;
    acked=true;return true;
   }
   return false;
  }catch{return false}
  finally{
   // Known request only; independent short cancellation on loss. Unknown submit outcome is never retried or enumerated.
   if(id&&!acked&&live()&&now()<expires){try{const n=await req("/api/request-nonce",{purpose:"cancel",request_id:id});if(validNonce(n))await req("/api/request-cancel",{request_id:id,nonce:n.nonce})}catch{}}
   busy=false;
  }
 };
}
