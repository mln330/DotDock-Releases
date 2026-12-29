import assert from 'node:assert/strict';
import {createServer as httpServer} from 'node:http';
import {createServer as httpsServer,request as httpsRequest} from 'node:https';
import {execFileSync} from 'node:child_process';
import fs from 'node:fs';import os from 'node:os';import path from 'node:path';
import {makeSiteOnlyHTTPS} from './site-only-https.mjs';
const local=httpServer((req,res)=>{assert.equal(req.headers['sec-fetch-mode'],'cors');res.end('ok')});
await new Promise(r=>local.listen(0,'127.0.0.1',r));
try{await fetch('http://127.0.0.1:'+local.address().port,{method:'POST',body:'{}'})}finally{await new Promise(r=>local.close(r))}
console.log('CONFIRMED native Node fetch sends sec-fetch-mode: cors.');
const dir=fs.mkdtempSync(path.join(os.tmpdir(),'dd-site-https-fixture-'));
const site='https://private.example.test',bearer='test-fixture-not-a-real-secret',key=path.join(dir,'key.pem'),cert=path.join(dir,'cert.pem');
let server;
try {
 execFileSync('openssl',['req','-x509','-newkey','rsa:2048','-nodes','-keyout',key,'-out',cert,'-days','1','-subj','/CN=private.example.test','-addext','subjectAltName=DNS:private.example.test'],{stdio:'ignore'});
 const certificate=fs.readFileSync(cert);let hits=0,mode='ok';
 server=httpsServer({key:fs.readFileSync(key),cert:certificate},(req,res)=>{
  hits++;assert.equal(req.headers['oai-sites-authorization'],'Bearer '+bearer);assert.equal(req.headers['sec-fetch-mode'],undefined);assert.equal(req.headers.origin,undefined);assert.equal(req.headers['sec-fetch-site'],undefined);assert.equal(req.headers['content-type'],'application/json');assert.equal(req.headers.host,'private.example.test:443');assert.equal(req.method,'POST');
  let text='';req.on('data',b=>text+=b);req.on('end',()=>{
   assert.deepEqual(JSON.parse(text),{synthetic:true});
   if(mode==='redirect'){res.writeHead(302,{location:'https://example.com'});res.end();return}
   if(mode==='worker403'){res.writeHead(403,{'content-type':'application/json','x-dd-commission-origin':'worker-v1'});res.end('{}');return}
   if(mode==='forbidden'){res.writeHead(403,{'content-type':'text/html'});res.end('private test body - never print');return}
   if(mode==='html'){res.writeHead(200,{'content-type':'text/html'});res.end('private test body - never print');return}
   if(mode==='big'){res.writeHead(200,{'content-type':'application/json'});res.end('x'.repeat(9000));return}
   if(mode==='stall')return;
   res.writeHead(200,{'content-type':'application/json'});res.end('{"state":"cleared","deleted":1}');
  })
 });
 await new Promise(r=>server.listen(0,'127.0.0.1',r));
 const injected=(opts,cb)=>{
  // Only fixture maps the fixed reserved hostname to loopback and trusts
  // fixture CA. Production code never accepts a custom CA or changes port.
  assert.equal(opts.hostname,'private.example.test');assert.equal(opts.servername,'private.example.test');assert.equal(opts.port,443);assert.equal(opts.rejectUnauthorized,true);assert.equal(opts.agent,false);
  return httpsRequest({...opts,port:server.address().port,headers:{...opts.headers,host:'private.example.test:443'},ca:certificate,lookup:(host,o,callback)=>o?.all?callback(null,[{address:'127.0.0.1',family:4}]):callback(null,'127.0.0.1',4)},cb)
 };
 const send=makeSiteOnlyHTTPS({siteOrigin:site,siteServiceBearer:bearer,request:injected,timeoutMs:250});
 const init={method:'POST',redirect:'error',body:'{"synthetic":true}'};
 const post=async()=>send(new URL('/api/commission/cleanup-probe',site),init);
 const r=await post();assert.deepEqual(await r.json(),{state:'cleared',deleted:1});
 await assert.rejects(send(new URL('https://other.example.test/api/commission/cleanup-probe'),init),/site_scope/);
 await assert.rejects(send(new URL('/arbitrary',site),init),/site_scope/);
 await assert.rejects(send(new URL('/api/commission/cleanup-probe?other=1',site),init),/site_scope/);
 assert.equal(hits,1);
 for(const [m,e] of [['redirect','site_http_302'],['forbidden','site_http_403'],['worker403','site_worker_http_403'],['html','site_media_html'],['big','site_response_size'],['stall','site_timeout']]){
  mode=m;await assert.rejects(post(),r=>r.message===e);
 }
 assert.equal(hits,7);console.log('PASS real local TLS fixture: hostname verified, no browser headers, supported exact POST only, redirect rejected, safe HTTP/media/size/timeout codes.');
}finally{
 if(server){server.closeAllConnections?.();await new Promise(r=>server.close(r))}
 // Only this freshly created fixture directory is removed.
 fs.rmSync(dir,{recursive:true,force:true});
}
