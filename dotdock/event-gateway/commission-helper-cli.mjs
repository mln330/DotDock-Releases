// Supervised one-time commissioning only. No listener. Read config once from
// non-echoed stdin; never write credentials, raw callback URLs or job data.
import {makeTrustedSender,pollTrustedHelper} from './trusted-commissioning-sender.mjs';
import {randomBytes,createHmac} from 'node:crypto';
import {makeSiteOnlyHTTPS} from './site-only-https.mjs';
const start=Date.now();let key,bearer;
const stageNames=new Set(['pull_authenticated','job_claimed','callback_dns','callback_tls','callback_response','receipt_signed','receipt_accepted','verification_complete','event_complete','qa_submitted','qa_rendered','qa_acknowledged','qa_board_virtual_frame','qa_board_native_snapshot']),seen=new Set();let phase='verification';
function stage(name,status){
 if(!stageNames.has(name)||seen.has(phase+':'+name))return;
 seen.add(phase+':'+name);
 console.log(JSON.stringify({stage:name,phase,elapsed_ms:Date.now()-start,...(name==='callback_response'&&Number.isInteger(status)&&status>=100&&status<=599?{status}:{})}));
 if(name==='verification_complete')phase='event';
}
function readConfigLine(){
 return new Promise((resolve,reject)=>{
  const input=process.stdin,tty=input.isTTY===true,prior=input.isRaw===true;let done=false,n=0;
  const scratch=Buffer.alloc(4096);
  // Raw-mode terminal disables echo before announcing readiness. For pipes,
  // no echo exists. Single newline ends input without waiting for EOF.
  function finish(error){
   if(done)return;done=true;clearTimeout(timer);
   input.removeListener('data',onData);input.removeListener('end',onEnd);input.removeListener('error',onError);
   input.pause();if(tty)try{input.setRawMode(prior)}catch{}
   input.unref?.();
   const raw=Buffer.from(scratch.subarray(0,n));scratch.fill(0);
   if(error){raw.fill(0);reject(Error(error));}else resolve(raw);
  }
  function onEnd(){finish(n?'':'input')}
  function onError(){finish('input')}
  function onData(chunk){
   if(!Buffer.isBuffer(chunk))chunk=Buffer.from(chunk);
   try{for(const b of chunk){
    if(b===10||b===13){finish(n?'':'input');break;}
    if(b===3||b===4||n===scratch.length){finish('input');break;}
    scratch[n++]=b;
   }}finally{chunk.fill(0)}
  }
  const timer=setTimeout(()=>finish('input'),20000);
  try{if(tty)input.setRawMode(true)}catch{finish('input');return;}
  input.on('data',onData);input.once('end',onEnd);input.once('error',onError);
  console.log('Ready for one private JSON line (input not echoed).');input.resume();
 });
}
try{
 const raw=await readConfigLine();let cfg;try{cfg=JSON.parse(raw.toString('utf8'))}finally{raw.fill(0)}
 const {siteOrigin,owner,scope,expiresMs}=cfg;
 if(typeof cfg.keyHex!=='string'||!/^[a-f0-9]{64}$/.test(cfg.keyHex)||typeof cfg.siteServiceBearer!=='string'||cfg.siteServiceBearer.length<16||cfg.siteServiceBearer.length>2048||/[\r\n]/.test(cfg.siteServiceBearer))throw Error('input');
 key=Buffer.from(cfg.keyHex,'hex');bearer=cfg.siteServiceBearer;cfg.keyHex='';cfg.siteServiceBearer='';
 if(cfg.mode==='clear_qa'){
  const url=new URL(siteOrigin);if(url.origin!==siteOrigin||url.protocol!=='https:'||!/^[a-f0-9]{64}$/.test(owner)||!/^[a-f0-9]{32}$/.test(scope)||!/^[a-f0-9]{32}$/.test(cfg.commissionId)||!Number.isSafeInteger(expiresMs)||expiresMs<=Date.now()||expiresMs-Date.now()>120000)throw Error('input');
  const v={owner,scope,op:'cleanup_qa',time:Date.now(),nonce:randomBytes(16).toString('hex'),commission_id:cfg.commissionId,expires:expiresMs};
  const proof=createHmac('sha256',key).update('dd-qa-cleanup-v1\0'+JSON.stringify(v)).digest('hex');
  const post=makeSiteOnlyHTTPS({siteOrigin,siteServiceBearer:bearer,timeoutMs:3000}),r=await post(new URL('/api/commission/cleanup-qa',url),{method:'POST',body:JSON.stringify({...v,proof}),redirect:'error'});
  const result=await r.json(),fields=['activation','outbox','request','session','proof','attempt'];if(result.state!=='cleared'||fields.some(k=>![0,1].includes(result[k]))||result.replays_retained!==true)throw Error('receipt_unsettled');
  console.log(JSON.stringify({state:'cleared',...Object.fromEntries(fields.map(k=>[k,result[k]])),replays_retained:true,elapsed_ms:Date.now()-start}));
 }else if(cfg.mode==='clear_probe'){
  const url=new URL(siteOrigin);
  if(url.origin!==siteOrigin||url.protocol!=='https:'||!/^[a-f0-9]{64}$/.test(owner)||!/^[a-f0-9]{32}$/.test(scope)||!/^[a-f0-9]{32}$/.test(cfg.probeId)||!Number.isSafeInteger(expiresMs)||expiresMs<=Date.now()||expiresMs-Date.now()>120000)throw Error('input');
  const v={owner,scope,op:'clear_probe',time:Date.now(),nonce:randomBytes(16).toString('hex'),probe_id:cfg.probeId,expires:expiresMs};
  const proof=createHmac('sha256',key).update('dd-probe-cleanup-v1\0'+JSON.stringify(v)).digest('hex');
  const post=makeSiteOnlyHTTPS({siteOrigin,siteServiceBearer:bearer,timeoutMs:3000});const r=await post(new URL('/api/commission/cleanup-probe',url),{method:'POST',body:JSON.stringify({...v,proof}),redirect:'error'});
  if(!r.ok||r.headers.get('content-type')?.split(';')[0]!=='application/json')throw Error('site_auth_or_response');
  const reader=r.body.getReader(),chunks=[];let n=0;
  try{for(;;){const {done,value}=await reader.read();if(done)break;n+=value.length;if(n>1024)throw Error('oversize_response');chunks.push(Buffer.from(value));}}finally{await reader.cancel().catch(()=>{})}
  const result=JSON.parse(Buffer.concat(chunks).toString('utf8'));
  if(result.state!=='cleared'||![0,1].includes(result.deleted))throw Error('receipt_unsettled');
  console.log(JSON.stringify({state:'cleared',deleted:result.deleted,elapsed_ms:Date.now()-start}));
 }else{
 const physical=cfg.mode==='qa_panel_one_request';
 const board=cfg.mode==='qa_device_one_request'||physical,qa=cfg.mode==='qa_one_request'||board;
 const renderQA=board?(await import('./qa-usb-renderer.mjs')).makeQaUsbRenderer({port:cfg.usbPort,stage,physical}):qa?(await import('./qa-native-renderer.mjs')).renderQA:null;
 const sender=makeTrustedSender({key,owner,scope,allowedHosts:new Set(['connectors.api.openai.com']),stage});
 const authFetch=makeSiteOnlyHTTPS({siteOrigin,siteServiceBearer:bearer});
 const result=await pollTrustedHelper({key,owner,scope,siteOrigin,expires:Math.min(expiresMs,Date.now()+((cfg.mode==='one_request'||qa)?120000:60000)),oneRequest:cfg.mode==='one_request'||qa,qa,renderQA,send:sender,randomId:()=>randomBytes(16).toString('hex'),authFetch,stage});
 console.log(JSON.stringify({state:result.state,elapsed_ms:Date.now()-start}));
 }
}catch(e){
 // Enumerate safe diagnostics only (no provider URL, secret, payload or arbitrary errors).
 const safe=new Set(['input','config','origin_or_expiry','site_scope','site_auth_or_response','expired','timeout','dns','nonpublic_or_unsupported_dns','peer_mismatch','invalid_response','request_error','response_error','oversize_response','receipt_unsettled','site_request_size','site_timeout','site_bad_status','site_media_html','site_media_other','site_response_encoding','site_response_size','site_response_error','site_request_error','auth','binding','job','job_schema','claim_auth','unexpected_job_kind','qa_state','qa_render','usb_port','headers','bad_b64','bad_callback','host_not_allowed','event','replay_or_capacity','invalid_job_state','response','invalid_pin','oversize','nonce','inactive','body','unverified_receipt']);
 console.log(JSON.stringify({state:'failed',reason:safe.has(e?.message)||/^site_(?:worker_)?http_[1-5][0-9]{2}$/.test(e?.message??'')?e.message:'transport_failure',elapsed_ms:Date.now()-start}));
 process.exitCode=1;
}finally{if(key)key.fill(0);bearer=undefined;}
