// Optional trusted-host QA adapter. No Site credential, transcript or account
// identity goes to the child or board. Only exact public synthetic ViewSpec,
// opaque request ID and payload digest. No listener, flash or automatic retry.
import {createHash} from 'node:crypto';
import {spawn} from 'node:child_process';
import {fileURLToPath} from 'node:url';
const cli=fileURLToPath(new URL('../../firmware/headless/usb-bench-cli.py',import.meta.url));
const id=/^[0-9a-f]{32}$/,sha=/^[0-9a-f]{64}$/;
const portPattern=/^(?:COM[1-9][0-9]{0,3}|\/dev\/tty(?:USB|ACM)[0-9]{1,3}|\/dev\/cu\.usb(?:serial|modem)[A-Za-z0-9._-]{1,64})$/;
const canonical=x=>Array.isArray(x)?'['+x.map(canonical).join(',')+']':x&&typeof x==='object'?'{'+Object.keys(x).sort().map(k=>JSON.stringify(k)+':'+canonical(x[k])).join(',')+'}':JSON.stringify(x);
const digest=b=>createHash('sha256').update(b).digest('hex');
function childEnv(){
 const allow=new Set(['path','systemroot','windir','temp','tmp','pythonpath','lang','lc_all','home','userprofile']);
 return Object.fromEntries(Object.entries(process.env).filter(([k])=>allow.has(k.toLowerCase())));
}
function callSerial({port,raw,requestId,timeoutMs,physical}){
 return new Promise(resolve=>{
  let settled=false,stdout=Buffer.alloc(0),stderrBytes=0;
  const finish=(value)=>{if(settled)return;settled=true;clearTimeout(timer);resolve(value)};
  let proc;
  try{proc=spawn(process.platform==='win32'?'python':'python3',[cli,'-','--port',port,'--id',requestId,'--receipt-json','--timeout',String(Math.max(1,Math.floor(timeoutMs/1000)-1)),...(physical?['--physical']:[])],
   {shell:false,windowsHide:true,stdio:['pipe','pipe','pipe'],env:childEnv()})}catch{return resolve(null)}
  const stop=()=>{try{proc.kill()}catch{}finish(null)};
  const timer=setTimeout(stop,timeoutMs);
  proc.stdout.on('data',chunk=>{if(stdout.length+chunk.length>1024){stop();return}stdout=Buffer.concat([stdout,chunk])});
  proc.stderr.on('data',chunk=>{stderrBytes+=chunk.length;if(stderrBytes>1024)stop()});
  proc.on('error',()=>finish(null));proc.stdin.on('error',()=>stop());
  proc.on('close',code=>{if(code!==0){finish(null);return}try{finish(JSON.parse(stdout.toString('utf8').trim()))}catch{finish(null)}});
  proc.stdin.end(raw);
 });
}
export function makeQaUsbRenderer({port,now=Date.now,send=callSerial,stage=()=>{},physical=false}={}){
 if(typeof port!=='string'||!portPattern.test(port)||typeof send!=='function'||typeof physical!=='boolean')throw Error('usb_port');
 let attempted=false;
 return async(view,expiresMs,meta)=>{
  // No replay or substitute fallback after even a failed physical attempt.
  if(attempted||!view||typeof view!=='object'||!meta||!id.test(meta.requestId??'')||!sha.test(meta.viewDigest??'')||
    !Number.isSafeInteger(expiresMs)||expiresMs-now()<2500)return false;
  const raw=Buffer.from(canonical(view),'utf8');
  if(raw.length<1||raw.length>6144||digest(raw)!==meta.viewDigest){raw.fill(0);return false}
  attempted=true;
  let rec;
  try{const timeoutMs=Math.min(15000,expiresMs-now());rec=await send({port,raw,requestId:meta.requestId,timeoutMs,physical})}
  catch{return false}finally{raw.fill(0)}
  if(!rec||rec.state!=='rendered'||rec.request_id!==meta.requestId||rec.digest!==meta.viewDigest||now()>=expiresMs)return false;
  if(physical){if(rec.native_snapshot_pixels!==153600||!sha.test(rec.native_snapshot_sha256??'')||'virtual_pixels' in rec)return false;}
  else if(rec.virtual_pixels!==153600||'native_snapshot_pixels' in rec||'native_snapshot_sha256' in rec)return false;
  stage(physical?'qa_board_native_snapshot':'qa_board_virtual_frame');
  return true;
 };
}
