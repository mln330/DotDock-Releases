// Unregistered Node transport prototype. No listener, credentials, network calls at import.
// Deliberately IPv4-only; refuse any mixed/IPv6 DNS response until independently audited v6 policy.
import {isIP} from 'node:net';
import {request as httpsRequest} from 'node:https';
import {lookup} from 'node:dns/promises';
import {createHmac,createHash,randomBytes,timingSafeEqual} from 'node:crypto';
const ID=/^[a-f0-9]{32}$/;
const SUB=/^sub_[a-f0-9]{64}$/;
export const EVENT='dotdock.request_ready';
const need=(v,s)=>{if(!v)throw new Error(s)};
const blocks=['0.0.0.0/8','10.0.0.0/8','100.64.0.0/10','127.0.0.0/8','168.63.129.16/32','169.254.0.0/16','172.16.0.0/12','192.0.0.0/24','192.0.2.0/24','192.88.99.0/24','192.168.0.0/16','198.18.0.0/15','198.51.100.0/24','203.0.113.0/24','224.0.0.0/4','240.0.0.0/4'];
const ipnum=s=>s.split('.').reduce((a,x)=>((a<<8)|Number(x))>>>0,0);
export function publicV4(ip){
 if(isIP(ip)!==4)return false;
 const n=ipnum(ip);
 return !blocks.some(c=>{const [base,p]=c.split('/');const mask=(0xffffffff<<(32-Number(p)))>>>0;return ((n&mask)>>>0)===((ipnum(base)&mask)>>>0)});
}
export function callbackURL(s,allowedHosts){
 need(typeof s==='string'&&s.length<=2048&&!/[\x00-\x20\x7f\\]/.test(s),'bad_callback');
 const u=new URL(s);need(u.protocol==='https:'&&!u.username&&!u.password&&!u.hash&&(!u.port||u.port==='443'),'bad_callback');
 need(/^(?=.{1,253}$)(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(u.hostname)&&!isIP(u.hostname)&&allowedHosts instanceof Set&&allowedHosts.has(u.hostname),'host_not_allowed');
 return u;
}
function key(secret){
 need(typeof secret==='string'&&/^whsec_[A-Za-z0-9+/]+={0,2}$/.test(secret),'bad_secret');
 const raw=secret.slice(6),b=Buffer.from(raw,'base64');
 need(b.length>=24&&b.length<=64&&b.toString('base64')===raw,'bad_secret');return b;
}
export function sign(sub,id,obj,ms){
 need(SUB.test(sub.id)&&/^(?:evt|msg_verification)_[a-f0-9]{32}$/.test(id)&&Number.isSafeInteger(ms),'bad_envelope');
 const body=Buffer.from(JSON.stringify(obj),'utf8');need(body.length<=2048,'oversize');
 const t=String(Math.floor(ms/1000)),k=key(sub.secret);
 let sig;try{sig=createHmac('sha256',k).update(id+'.'+t+'.').update(body).digest('base64')}finally{k.fill(0)}
 return {body,headers:{'Content-Type':'application/json','Content-Length':String(body.length),'webhook-id':id,'webhook-timestamp':t,'webhook-signature':'v1,'+sig,'X-MCP-Subscription-Id':sub.id}};
}
const deadline=(p,ms)=>{let t;return Promise.race([p,new Promise((_,r)=>{t=setTimeout(()=>r(Error('timeout')),ms)})]).finally(()=>clearTimeout(t))};
export function makeTransport({allowedHosts,resolve=(host)=>lookup(host,{all:true,verbatim:true}),request=httpsRequest,clock=Date.now}){
 // Trusted server configuration only. No client chooses resolver/request implementation.
 return async function send(sub,wire,checkActive,expires){
  const start=clock(),u=callbackURL(sub.url,allowedHosts);
  const fresh=()=>Number.isSafeInteger(expires)&&clock()<expires&&clock()-start<10000&&clock()>=start;
  need(fresh()&&await checkActive(),'inactive');
  const answers=await deadline(resolve(u.hostname),Math.min(2500,expires-clock()));
  need(Array.isArray(answers)&&answers.length>0&&answers.length<=8&&answers.every(a=>a&&a.family===4&&publicV4(a.address)),'nonpublic_dns');
  const pin=answers[0].address; // dial only this exact IP, never perform second resolution
  need(fresh()&&await checkActive(),'inactive');
  const budget=Math.min(10000-(clock()-start),expires-clock());
  need(budget>0,'expired');
  return await new Promise((res,rej)=>{
   let done=false,r,timer;
   const finish=(e,v)=>{if(done)return;done=true;clearTimeout(timer);if(e){r?.destroy();rej(e)}else res(v)};
   // Disable pooled sockets and proxies; original hostname and SNI remain TLS verify name.
   const options={protocol:'https:',hostname:u.hostname,servername:u.hostname,port:443,path:u.pathname+u.search,method:'POST',agent:false,family:4,autoSelectFamily:false,rejectUnauthorized:true,headers:wire.headers,
    lookup(host,opt,cb){if(host!==u.hostname)return cb(Error('hostname_changed'));if(opt?.all)return cb(null,[{address:pin,family:4}]);cb(null,pin,4)}};
   timer=setTimeout(()=>finish(Error('timeout')),budget);
   try{r=request(options,response=>{
    const status=response.statusCode||0;
    if(status>=300&&status<400){response.destroy();finish(Error('redirect'));return}
    let count=0;const chunks=[];
    response.on('data',chunk=>{count+=chunk.length;if(count>2048){response.destroy();finish(Error('oversize_response'))}else chunks.push(chunk)});
    response.on('error',()=>finish(Error('response_error')));
    response.on('end',()=>{if(!fresh())finish(Error('expired'));else finish(null,{status,body:Buffer.concat(chunks),contentType:response.headers['content-type']})});
   });
   r.on('error',()=>finish(Error('request_error')));
   r.end(wire.body);
   }catch{finish(Error('request_error'))}
  });
 };
}
export function subscriptionId(owner,scope,url){
 need(ID.test(scope)&&typeof owner==='string'&&owner.length>0&&owner.length<=256,'invalid_owner');
 return 'sub_'+createHash('sha256').update(JSON.stringify([owner,scope,url,EVENT])).digest('hex');
}
export async function verifyChallenge(sub,send,checkActive,expires,clock=Date.now){
 const challenge=randomBytes(24).toString('hex'),id='msg_verification_'+randomBytes(16).toString('hex');
 const r=await send(sub,sign(sub,id,{type:'verification',challenge},clock()),checkActive,expires);
 need(r.status>=200&&r.status<300&&r.contentType?.split(';')[0].trim().toLowerCase()==='application/json','challenge_failed');
 let v;try{v=JSON.parse(r.body.toString('utf8'))}catch{throw Error('challenge_failed')}
 need(v&&typeof v==='object'&&!Array.isArray(v)&&Object.keys(v).length===1&&typeof v.challenge==='string','challenge_failed');
 const a=Buffer.from(challenge),b=Buffer.from(v.challenge);need(a.length===b.length&&timingSafeEqual(a,b),'challenge_failed');
 need(clock()<expires&&await checkActive(),'inactive');return true;
}
export function eventEnvelope(requestId,eventId,createdMs){
 need(ID.test(requestId)&&/^evt_[a-f0-9]{32}$/.test(eventId)&&Number.isSafeInteger(createdMs),'bad_event');
 return {eventId,name:EVENT,timestamp:new Date(createdMs).toISOString(),data:{request_id:requestId},cursor:null};
}
export async function deliver(sub,job,send,checkActive,clock=Date.now){
 // Caller must load active subscription + immutable job from durable transactional outbox.
 need(job&&ID.test(job.requestId)&&job.expires>clock()&&job.attempts>=0&&job.attempts<3&&sub.expires>clock(),'inactive');
 const event=eventEnvelope(job.requestId,job.eventId,job.created);
 return send(sub,sign(sub,event.eventId,event,clock()),checkActive,Math.min(sub.expires,job.expires));
}