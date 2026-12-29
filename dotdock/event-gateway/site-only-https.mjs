// Site service client: explicit HTTPS without fetch's browser metadata.
// Credential only in caller RAM; no redirects, proxies, or other origins.
import {request as httpsRequest} from 'node:https';
const allowedPaths=new Set(['/api/commission/pull','/api/commission/receipt','/api/commission/check','/api/commission/qa-submit','/api/commission/qa-state','/api/commission/qa-ack','/api/commission/cleanup-probe','/api/commission/cleanup-qa']);
const fail=(p,msg)=>{if(!p)throw Error(msg)};
export function makeSiteOnlyHTTPS({siteOrigin,siteServiceBearer,request=httpsRequest,timeoutMs=1500}){
 const base=new URL(siteOrigin);
 fail(base.protocol==='https:'&&base.origin===siteOrigin&&(!base.port||base.port==='443')&&!base.username&&!base.password&&!base.search&&!base.hash&&base.pathname==='/'&&typeof siteServiceBearer==='string'&&siteServiceBearer.length>=16&&siteServiceBearer.length<=2048&&!/[\x00-\x20\x7f]/.test(siteServiceBearer)&&Number.isInteger(timeoutMs)&&timeoutMs>0&&timeoutMs<=3000,'site_scope');
 return async function siteOnlyPost(url,init){
  const u=new URL(url);
  fail(u.origin===siteOrigin&&allowedPaths.has(u.pathname)&&!u.search&&!u.hash&&!u.username&&!u.password&&init?.method==='POST'&&init.redirect==='error'&&typeof init.body==='string','site_scope');
  const body=Buffer.from(init.body,'utf8');fail(body.length>0&&body.length<=8192,'site_request_size');
  return new Promise((resolve,reject)=>{
   let req,timer,done=false;
   const finish=(error,result)=>{if(done)return;done=true;clearTimeout(timer);body.fill(0);if(error){req?.destroy();reject(Error(error))}else resolve(result)};
   timer=setTimeout(()=>finish('site_timeout'),timeoutMs);
   try{
    req=request({protocol:'https:',hostname:base.hostname,servername:base.hostname,port:443,path:u.pathname,method:'POST',agent:false,rejectUnauthorized:true,
     headers:{'Content-Type':'application/json','Content-Length':String(body.length),'OAI-Sites-Authorization':'Bearer '+siteServiceBearer,'Connection':'close','Accept':'application/json'}},res=>{
     const status=Number(res.statusCode)||0;
     if(status<200||status>=300){finish(status>=100&&status<=599?(res.headers['x-dd-commission-origin']==='worker-v1'?'site_worker_http_':'site_http_')+status:'site_bad_status');res.destroy();return}
     const type=typeof res.headers['content-type']==='string'?res.headers['content-type'].split(';')[0].trim().toLowerCase():'';
     if(type!=='application/json'||res.headers.location||res.headers['content-encoding']){
      finish(type==='text/html'?'site_media_html':type==='application/json'?'site_response_encoding':'site_media_other');res.destroy();return;
     }
     const len=res.headers['content-length'];if(len!==undefined&&(!/^\d{1,5}$/.test(String(len))||Number(len)>8192)){finish('site_response_size');res.destroy();return}
     let n=0,parts=[];
     res.on('data',b=>{n+=b.length;if(n>8192){finish('site_response_size');res.destroy()}else parts.push(b)});
     res.on('error',()=>finish('site_response_error'));
     res.on('aborted',()=>finish('site_response_error'));
     res.on('end',()=>{
      if(done)return;
      if(len!==undefined&&n!==Number(len)){finish('site_response_size');return}
      try{finish(null,new Response(Buffer.concat(parts),{status,headers:{'content-type':'application/json'}}))}catch{finish('site_response_error')}
     });
    });
    req.on('error',()=>finish('site_request_error'));
    req.end(body);
   }catch{finish('site_request_error')}
  })
 }
}
