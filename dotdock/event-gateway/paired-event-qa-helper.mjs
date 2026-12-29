// Trusted commissioning helper for one synthetic-only paired event. This is
// the test harness, not the final device networking path. No user token,
// no arbitrary URL, no callback signing secret, no inbound socket.
import {createHash,createHmac,randomBytes,timingSafeEqual} from 'node:crypto';
import {request as https} from 'node:https';
import {completePublicV4,pinnedSignedPost} from './trusted-commissioning-sender.mjs';
const exact=(v,k)=>v&&typeof v==='object'&&!Array.isArray(v)&&Object.keys(v).sort().join(',')===k.slice().sort().join(',');
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s),check=x=>{if(!x)throw Error('denied')};
const tag=(key,d,raw)=>createHmac('sha256',key).update(d+'\0'+raw).digest('hex');
const equal=(a,b)=>hex(a,64)&&hex(b,64)&&timingSafeEqual(Buffer.from(a,'hex'),Buffer.from(b,'hex'));
const decode=(s,max)=>{check(typeof s==='string'&&s.length<=4*Math.ceil(max/3));const b=Buffer.from(s,'base64');check(b.length<=max&&b.toString('base64')===s);return b;};
export function makePairedQaSender({key,owner,scope,box,resolve=completePublicV4,post=pinnedSignedPost,now=Date.now}){
 check(Buffer.isBuffer(key)&&key.length===32&&hex(owner,64)&&hex(scope,32)&&hex(box,32));const used=new Set();
 return async envelope=>{
  check(exact(envelope,['raw','tag'])&&typeof envelope.raw==='string'&&envelope.raw.length<=4096&&equal(envelope.tag,tag(key,'dd-paired-job-v1',envelope.raw)));
  const j=JSON.parse(envelope.raw),start=now();check(exact(j,['version','owner','scope','box','id','nonce','expires','url','headers','bodyB64'])&&j.version===1&&j.owner===owner&&j.scope===scope&&j.box===box&&hex(j.id,32)&&hex(j.nonce,32)&&!used.has(j.nonce)&&used.size<2&&Number.isSafeInteger(j.expires)&&j.expires>start&&j.expires<=start+10000);
  const u=new URL(j.url);check(u.protocol==='https:'&&u.hostname==='connectors.api.openai.com'&&!u.port&&!u.username&&!u.password&&!u.hash&&u.pathname.length>=2&&u.pathname[0]==='/'&&u.pathname[1]!=='/'&&u.pathname.length+u.search.length<=1024);
  const h=j.headers,b=decode(j.bodyB64,2048);
  check(exact(h,['Content-Type','Content-Length','webhook-id','webhook-timestamp','webhook-signature','X-MCP-Subscription-Id'])&&h['Content-Type']==='application/json'&&h['Content-Length']===String(b.length)&&/^\d{10}$/.test(h['webhook-timestamp'])&&Math.abs(start/1000-Number(h['webhook-timestamp']))<=30&&/^v1,[A-Za-z0-9+/]{43}=$/.test(h['webhook-signature'])&&/^sub_[a-f0-9]{64}$/.test(h['X-MCP-Subscription-Id']));
  const v=JSON.parse(b.toString('utf8'));
  const verification=exact(v,['type','challenge'])&&v.type==='verification'&&hex(v.challenge,48)&&/^msg_verification_[a-f0-9]{32}$/.test(h['webhook-id']);
  const event=exact(v,['eventId','name','timestamp','data','cursor'])&&v.eventId===h['webhook-id']&&/^evt_[a-f0-9]{32}$/.test(v.eventId)&&v.name==='dotdock.request_ready'&&typeof v.timestamp==='string'&&v.timestamp.length===24&&v.cursor===null&&exact(v.data,['box','request_id'])&&v.data.box===box&&hex(v.data.request_id,32);
  check(verification||event);used.add(j.nonce);
  const addrs=await resolve(u.hostname,{timeoutMs:Math.min(2000,j.expires-now())});check(j.expires>now()&&Array.isArray(addrs)&&addrs.length>0);
  const r=await post(u,b,h,addrs[0],j.expires-now());check(j.expires>now()&&exact(r,['status','contentType','bodyB64'])&&Number.isInteger(r.status)&&r.status>=200&&r.status<300&&typeof r.contentType==='string'&&r.contentType.length<=128);decode(r.bodyB64,2048);
  const raw=JSON.stringify({version:1,owner,scope,box,id:j.id,nonce:j.nonce,expires:j.expires,...r});
  return {kind:verification?'verification':'event',receipt:{raw,tag:tag(key,'dd-paired-receipt-v1',raw)}};
 };
}
function sitePost(base,path,body){
 check(['/device/event/pull','/device/event/receipt'].includes(path));
 const data=Buffer.from(JSON.stringify(body));
 return new Promise((resolve,reject)=>{let req,done=false;const timer=setTimeout(()=>finish(Error('site_timeout')),4000);function finish(e,v){if(done)return;done=true;clearTimeout(timer);data.fill(0);if(e){req?.destroy();reject(e);}else resolve(v);}
  req=https({protocol:'https:',hostname:base.hostname,servername:base.hostname,port:443,path,method:'POST',rejectUnauthorized:true,agent:false,headers:{'Content-Type':'application/json','Content-Length':String(data.length)}},r=>{
   if(r.statusCode!==200||r.headers.location||r.headers['content-encoding']||r.headers['content-type']!=='application/json'){r.destroy();finish(Error('site_denied'));return;}
   let parts=[],size=0;r.on('data',b=>{size+=b.length;if(size>8192){r.destroy();finish(Error('site_bounds'));}else parts.push(b)});r.on('error',()=>finish(Error('site_rx')));r.on('aborted',()=>finish(Error('site_rx')));r.on('end',()=>{try{finish(null,JSON.parse(Buffer.concat(parts).toString('utf8')))}catch{finish(Error('site_json'))}});
  });req.on('error',()=>finish(Error('site_tx')));req.end(data);
 });
}
export async function runPairedQaHelper({siteOrigin,owner,scope,box,key,expires,send,transport=sitePost,now=Date.now,sleep=ms=>new Promise(r=>setTimeout(r,ms)),stage=()=>{}}){
 const base=new URL(siteOrigin);check(base.protocol==='https:'&&base.origin===siteOrigin&&base.hostname.endsWith('.chatgpt.site')&&base.pathname==='/'&&!base.username&&!base.password&&!base.search&&!base.hash&&!base.port&&Number.isSafeInteger(expires)&&expires>now()&&expires-now()<=120000);
 const sender=send??makePairedQaSender({key,owner,scope,box,now});
 async function call(op,receipt){const ts=now(),nonce=randomBytes(16).toString('hex'),tail=receipt?'\n'+createHash('sha256').update(JSON.stringify([receipt.raw,receipt.tag])).digest('hex'):'';return transport(base,'/device/event/'+op,{box,ts,nonce,proof:createHmac('sha256',key).update('dd-paired-helper-v1\n'+op+'\n'+box+'\n'+ts+'\n'+nonce+tail).digest('hex'),...(receipt?{receipt}:{})})}
 let stages=0;
 while(now()<expires&&stages<2){
  const j=await call('pull');if(j.state==='empty'){await sleep(250);continue;}check(j.state==='leased'&&j.scope===scope);
  const x=await sender(j.job);const r=await call('receipt',x.receipt);check(r.state===(x.kind==='verification'?'armed':'delivered'));await stage(r.state);stages++;if(r.state==='delivered')break;
 }
 return {stages,delivered:stages===2};
}
