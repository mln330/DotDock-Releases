// One-shot unattended commissioning harness for an explicitly separate synthetic
// fixture identity. Never use for real enrollment, voice, or account data.
// Only a genuine Dot event may publish the response; the harness cannot publish.
import {createHash,createHmac,randomBytes} from 'node:crypto';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {runPairedQaHelper} from './paired-event-qa-helper.mjs';
const check=x=>{if(!x)throw Error('qa_gate')};
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
const exact=(o,k)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===k.slice().sort().join(',');
const portPattern=/^(?:COM[1-9][0-9]{0,3}|\/dev\/tty(?:USB|ACM)[0-9]{1,3}|\/dev\/cu\.usb(?:serial|modem)[A-Za-z0-9._-]{1,64})$/;
const sha=s=>createHash('sha256').update(s).digest('hex');
const boardCli=fileURLToPath(new URL('../../firmware/headless/mailbox-qa-cli.py',import.meta.url));
const allowedEnv=new Set(['path','systemroot','windir','temp','tmp','pythonpath','lang','lc_all','home','userprofile']);
function boardCommand(port,cfg,timeoutMs){
 return new Promise((resolve,reject)=>{
  let child,finished=false,out=Buffer.alloc(0),err=0;
  const input=Buffer.from(JSON.stringify(cfg));
  const finish=(ok,val)=>{if(finished)return;finished=true;clearTimeout(timer);input.fill(0);ok?resolve(val):reject(Error('board_gate'));};
  const stop=()=>{try{child?.kill()}catch{}finish(false);};
  const timer=setTimeout(stop,timeoutMs);
  try{child=spawn(process.platform==='win32'?'python':'python3',[boardCli,'--port',port],{shell:false,windowsHide:true,stdio:['pipe','pipe','pipe'],env:Object.fromEntries(Object.entries(process.env).filter(([k])=>allowedEnv.has(k.toLowerCase())))})}catch{return stop();}
  child.stdout.on('data',b=>{if(out.length+b.length>2048)return stop();out=Buffer.concat([out,b]);});
  child.stderr.on('data',b=>{err+=b.length;if(err>1024)stop();});
  child.on('error',stop);child.stdin.on('error',stop);
  child.on('close',code=>{if(code!==0)return finish(false);try{finish(true,JSON.parse(out.toString('utf8')))}catch{return finish(false);}});
  child.stdin.end(input);
 });
}
async function readMailbox(origin,box,reader,now){
 const ts=now(),nonce=randomBytes(16).toString('hex');
 const proof=createHmac('sha256',Buffer.from(reader,'hex')).update('read\n'+box+'\n'+ts+'\n'+nonce).digest('hex');
 const r=await fetch(origin+'/device/read',{method:'POST',redirect:'error',headers:{'Content-Type':'application/json'},body:JSON.stringify({box,ts,nonce,proof}),signal:AbortSignal.timeout(3000)});
 if(r.status===404){await r.body?.cancel();return null;}
 check(r.status===200&&r.headers.get('content-type')?.split(';')[0]==='application/json');
 const rd=r.body.getReader();let n=0;const chunks=[];
 try{for(;;){const {done,value}=await rd.read();if(done)break;n+=value.byteLength;check(n<=14000);chunks.push(Buffer.from(value));}}finally{await rd.cancel().catch(()=>{});}
 return JSON.parse(Buffer.concat(chunks).toString('utf8'));
}
export function expectedPhysicalDigest(requestId,sample){
 check(hex(requestId,32)&&[1,2].includes(sample));
 return sha(JSON.stringify({version:2,view_id:'qa-'+requestId,title:'Secure device test '+(sample===1?'A':'B'),nodes:[{type:'hero',icon:'check',label:'Paired transport',value:sample===1?'A':'B',detail:sample===1?'No account data':'Different verified frame'}]}));
}
export async function runPhysicalEventQA(c,{now=Date.now,sleep=ms=>new Promise(r=>setTimeout(r,ms)),helper=runPairedQaHelper,board=boardCommand,read=readMailbox,stage=()=>{}}={}){
 check(exact(c,['mode','siteOrigin','owner','scope','box','helperKey','reader','status','expires','port','sample'])&&c.mode==='separate_synthetic_fixture'&&hex(c.owner,64)&&hex(c.scope,32)&&hex(c.box,32)&&hex(c.helperKey,64)&&hex(c.reader,64)&&hex(c.status,64)&&new Set([c.helperKey,c.reader,c.status]).size===3&&portPattern.test(c.port)&&[1,2].includes(c.sample));
 const u=new URL(c.siteOrigin);check(u.protocol==='https:'&&u.origin===c.siteOrigin&&u.hostname.endsWith('.chatgpt.site')&&!u.port&&!u.username&&!u.password&&Number.isSafeInteger(c.expires)&&c.expires-now()>=10000&&c.expires-now()<=120000);
 const key=Buffer.from(c.helperKey,'hex');let requested=null,armed=false,delivered=false;
 const command=async(sample)=>{const t=now();check(c.expires-t>=3000);return board(c.port,{origin:c.siteOrigin,box:c.box,reader:c.reader,status:c.status,utc_ms:t,last_seq:0,...(sample?{sample}:{})},Math.min(20000,c.expires-t));};
 try{
  const result=await helper({siteOrigin:c.siteOrigin,owner:c.owner,scope:c.scope,box:c.box,key,expires:c.expires,now,sleep,stage:async s=>{
   if(s==='armed'){check(!armed&&!delivered);armed=true;stage('provider_verification_accepted');const r=await command(c.sample);check(r?.state==='requested'&&hex(r.request_id,32));requested=r.request_id;stage('physical_https_request_accepted');}
   else if(s==='delivered'){check(armed&&requested&&!delivered);delivered=true;stage('provider_event_accepted');}
   else throw Error('qa_gate');
  }});
  check(result?.delivered===true&&result.stages===2&&armed&&delivered&&requested);
  // Wait only for the actual owner handler. No local claim/publish or fallback.
  while(now()+3000<c.expires){
   const wire=await read(c.siteOrigin,c.box,c.reader,now);
   if(!wire){await sleep(2000);continue;}
   check(Array.isArray(wire)&&wire.length===8&&wire[0]===1&&wire[1]===c.box&&wire[2]===1&&Number.isSafeInteger(wire[3])&&Number.isSafeInteger(wire[4])&&wire[4]>now()&&wire[4]<=c.expires+120000&&hex(wire[5],24)&&typeof wire[6]==='string'&&wire[6].length>=2&&wire[6].length<=13600&&wire[6].length%2===0&&hex(wire[6],wire[6].length)&&hex(wire[7],32));
   stage('encrypted_reply_visible');
   const receipt=await command(0);
   check(receipt?.state==='rendered'&&receipt.sequence===1&&receipt.virtual_pixels===153600&&receipt.digest===expectedPhysicalDigest(requested,c.sample)&&now()<c.expires);
   stage('matching_native_render_ack');return {state:'rendered',request_id:requested,sequence:receipt.sequence,digest:receipt.digest,virtual_pixels:receipt.virtual_pixels,runtime_metrics:receipt.runtime_metrics};
  }
  throw Error('qa_gate');
 }finally{key.fill(0);}
}
