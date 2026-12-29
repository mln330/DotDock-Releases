// Owner-authenticated transport calls this with one fresh response.
// Do not persist private snapshots in localStorage. No model requests.
export function makeStatusDelivery({apply,clear,now=Date.now,setTimer=setTimeout,cancelTimer=clearTimeout}){
 let last=null,timer=null,generation=0;
 const reset=()=>{generation++;if(timer!==null)cancelTimer(timer);timer=null;last=null;clear();};
 const accept=data=>{
  const t=now(), pub=data?.published_ms, end=data?.expires_ms, raw=data?.snapshot_json;
  const ttl=end-t,age=Math.max(0,Math.floor((t-pub)/1000));
  if(data?.state!=='ready'||!Number.isSafeInteger(pub)||!Number.isSafeInteger(end)||pub>t+1000||end<=pub||ttl<=0||ttl>9000000||age>9000||
     typeof raw!=='string'||new TextEncoder().encode(raw).length>7800){reset();return 'invalid';}
  if(last&&pub<last.pub){reset();return 'invalid';}
  // Identical authenticated receipt: no reparse or LVGL rebuild; leave original absolute expiry timer in place.
  if(last&&last.pub===pub&&last.end===end&&last.raw===raw)return 'unchanged';
  if(apply(raw,ttl,age)!==1){reset();return 'invalid';}
  if(timer!==null)cancelTimer(timer);
  last={pub,end,raw};const g=++generation;
  timer=setTimer(()=>{if(g===generation)reset();},ttl);
  return 'applied';
 };
 return {accept,reset};
}
