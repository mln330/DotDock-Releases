const J={'Cache-Control':'no-store','X-Content-Type-Options':'nosniff','Referrer-Policy':'no-referrer','Content-Security-Policy':"default-src 'none'; frame-ancestors 'none'; base-uri 'none'"};
const json=(v,status=200)=>new Response(JSON.stringify(v),{status,headers:{...J,'Content-Type':'application/json'}});
const must=v=>{if(!v)throw Error('denied')};
async function bounded(req,max,typ,deadline){
 const n=Number(req.headers.get('content-length'));must(Number.isSafeInteger(n)&&n>0&&n<=max&&String(n)===req.headers.get('content-length')&&req.headers.get('content-type')===typ&&!req.headers.has('content-encoding')&&!req.headers.has('transfer-encoding')&&req.body);
 const r=req.body.getReader(),out=new Uint8Array(n);let offset=0,timer;
 const t=new Promise((_,reject)=>{timer=setTimeout(()=>reject(Error('denied')),Math.max(0,Math.min(12000,deadline-Date.now())))});
 try{for(;;){const x=await Promise.race([r.read(),t]);if(x.done)break;must(x.value instanceof Uint8Array&&x.value.length>0&&offset+x.value.length<=n);out.set(x.value,offset);offset+=x.value.length}must(offset===n&&!req.signal.aborted&&Date.now()<deadline);return out}
 catch(e){out.fill(0);void r.cancel().catch(()=>{});throw e}finally{clearTimeout(timer);try{r.releaseLock()}catch{}}
}
export function createNativeAudioHandler({origin,channel,enabled=false}){
 return async req=>{try{
  const u=new URL(req.url);must(enabled&&u.origin===origin&&!u.search&&req.method==='POST');
  if(u.pathname==='/durable/device/voice/audio-upload'){
   const h=req.headers.get('x-dd-native-audio');must(typeof h==='string'&&h.length<=1024);
   const a=JSON.parse(h);must(Number.isSafeInteger(a.length)&&req.headers.get('content-length')===String(a.length+16));
   const r=await channel.reserve(a);const b=await bounded(req,r.length+16,'application/octet-stream',r.expires);
   try{return json(await channel.upload(r,b),202)}finally{b.fill(0)}
  }
  must(u.pathname==='/durable/device/voice/audio-offer'||u.pathname==='/durable/device/voice/audio-playback'||u.pathname==='/durable/device/voice/audio-playback-v2'||u.pathname==='/durable/device/voice/audio-cancel');
  const b=await bounded(req,512,'application/json',Date.now()+6000);let a;try{a=JSON.parse(new TextDecoder('utf-8',{fatal:true}).decode(b))}finally{b.fill(0)}
  if(u.pathname.endsWith('/audio-offer'))return json(await channel.offer(a));
  if(u.pathname.endsWith('/audio-cancel'))return json(await channel.cancel(a));
  if(u.pathname.endsWith('/audio-playback-v2')){
   const p=await channel.playbackPoll(a);return p.status===202?json(p.body,202):new Response(p.wire,{headers:{...J,'Content-Type':'application/octet-stream'}});
  }
  const wire=await channel.playback(a);return new Response(wire,{headers:{...J,'Content-Type':'application/octet-stream'}});
 }catch{return json({error:'denied'},403)}}
}
