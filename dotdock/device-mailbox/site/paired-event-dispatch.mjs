// Internal synthetic-only callback preparation. No HTTP routes or external
// fetch here; use a verified owner-bound transport, never a public proxy.
const E=new TextEncoder(),D=new TextDecoder('utf-8',{fatal:true});
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s);
const hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
const rand=()=>hx(crypto.getRandomValues(new Uint8Array(16)));
const bytes=s=>Uint8Array.from(s.match(/../g),v=>parseInt(v,16));
const exact=(x,k)=>x&&typeof x==='object'&&!Array.isArray(x)&&Object.keys(x).sort().join(',')===k.slice().sort().join(',');
const check=x=>{if(!x)throw Error('denied')};
const hash=async x=>hx(await crypto.subtle.digest('SHA-256',E.encode(x)));
const hmac=async (key,msg)=>new Uint8Array(await crypto.subtle.sign('HMAC',await crypto.subtle.importKey('raw',key,{name:'HMAC',hash:'SHA-256'},false,['sign']),E.encode(msg)));
const b64=a=>btoa(String.fromCharCode(...a));
function decode(s,max){check(typeof s==='string'&&s.length<=4*Math.ceil(max/3)&&/^(?:[A-Za-z0-9+/]{4})*(?:[A-Za-z0-9+/]{2}==|[A-Za-z0-9+/]{3}=)?$/.test(s));const a=Uint8Array.from(atob(s),x=>x.charCodeAt(0));check(a.length<=max&&b64(a)===s);return a;}
const secretKey=s=>{check(typeof s==='string'&&s.startsWith('whsec_'));const k=decode(s.slice(6),64);check(k.length>=24);return k};
const bind=(c,box)=>{check(c.mode==='synthetic'&&hex(c.scope,32)&&hex(c.owner,64)&&hex(box,32));return [c.scope,c.owner,box];};
function callback(url){
 check(typeof url==='string'&&url.length<=2048);
 const u=new URL(url);check(u.protocol==='https:'&&u.hostname==='connectors.api.openai.com'&&!u.port&&!u.username&&!u.password&&!u.hash&&u.pathname.length>=2&&u.pathname.startsWith('/')&&!u.pathname.startsWith('//')&&u.pathname.length+u.search.length<=1024&&/^[!-~]+$/.test(u.pathname+u.search)&&!/[\\\\#]/.test(u.pathname+u.search));return u.href;
}
async function wrapping(key){check(hex(key,64));return crypto.subtle.importKey('raw',bytes(key),'AES-GCM',false,['encrypt','decrypt']);}
export async function sealEventSecret(key,c,box,kind,id,expires,value){
 const aad=E.encode(JSON.stringify(['dotdock/paired-event/v1',...bind(c,box),kind,id,expires])),iv=crypto.getRandomValues(new Uint8Array(12));
 const cipher=await crypto.subtle.encrypt({name:'AES-GCM',iv,additionalData:aad},await wrapping(key),E.encode(JSON.stringify(value)));return {iv:hx(iv),ciphertext:hx(cipher)};
}
export async function openEventSecret(key,c,box,kind,id,expires,iv,ciphertext){
 check(hex(iv,24)&&typeof ciphertext==='string'&&ciphertext.length>=32&&ciphertext.length<=16384&&ciphertext.length%2===0&&hex(ciphertext,ciphertext.length));
 const aad=E.encode(JSON.stringify(['dotdock/paired-event/v1',...bind(c,box),kind,id,expires]));
 return JSON.parse(D.decode(await crypto.subtle.decrypt({name:'AES-GCM',iv:bytes(iv),additionalData:aad},await wrapping(key),bytes(ciphertext))));
}
export async function makePairedSubscription(c,box,p,now){
 check(bind(c,box)&&p&&p.name==='dotdock.request_ready'&&exact(p.arguments??{},[])&&exact(p.delivery,['mode','url','secret'])&&p.delivery.mode==='webhook'&&(p.cursor===undefined||p.cursor===null)&&Number.isSafeInteger(now)&&c.expires>now);
 const url=callback(p.delivery.url),k=secretKey(p.delivery.secret);k.fill(0);
 const subscription='sub_'+await hash(JSON.stringify([c.scope,c.owner,box,url,'dotdock.request_ready']));
 return {subscription,url,secret:p.delivery.secret,expires:c.expires};
}
// A bounded exact provider request, signed with provider-issued secret; only
// opaque IDs in the event, never a transcript, user status or instructions.
export async function makePairedCallbackJob(c,box,sub,kind,now,queued=null){
 check(bind(c,box)&&sub&&/^sub_[a-f0-9]{64}$/.test(sub.subscription)&&sub.expires<=c.expires&&sub.expires>now);
 const url=callback(sub.url),expires=Math.min(sub.expires,now+9500,queued?.expires??Number.MAX_SAFE_INTEGER);
 check(Number.isSafeInteger(now)&&Number.isSafeInteger(expires)&&expires>now);
 let body,id,rid='',challenge='';
 if(kind==='verification'){check(!queued);id='msg_verification_'+rand();challenge=hx(crypto.getRandomValues(new Uint8Array(24)));body=JSON.stringify({type:'verification',challenge});}
 else {check(kind==='event'&&queued&&queued.scope===c.scope&&queued.owner_scope===c.owner&&queued.box===box&&queued.state==='pending'&&hex(queued.request_id,32)&&/^evt_[a-f0-9]{32}$/.test(queued.event_id)&&queued.created_ms<=now);id=queued.event_id;rid=queued.request_id;body=JSON.stringify({eventId:id,name:'dotdock.request_ready',timestamp:new Date(queued.created_ms).toISOString(),data:{request_id:rid,box},cursor:null});}
 const ts=String(Math.floor(now/1000)),key=secretKey(sub.secret);let sig;
 try{sig=b64(await hmac(key,id+'.'+ts+'.'+body));}finally{key.fill(0);}
 const payload={version:1,owner:c.owner,scope:c.scope,box,id:rand(),nonce:rand(),expires,url,headers:{'Content-Type':'application/json','Content-Length':String(E.encode(body).length),'webhook-id':id,'webhook-timestamp':ts,'webhook-signature':'v1,'+sig,'X-MCP-Subscription-Id':sub.subscription},bodyB64:b64(E.encode(body))};
 return {payload,requestId:rid,challenge};
}
// The paired reader key can authenticate a transport message but cannot prove
// a provider TLS response by itself. The caller must independently trust the
// sender path (secure commissioned native transport or isolated QA helper).
// An actual model wake/claim is an additional independent live gate.
export async function signPairedJob(key,payload){check(hex(key,64));const raw=JSON.stringify(payload),tag=hx(await hmac(bytes(key),'dd-paired-job-v1\0'+raw));return {raw,tag};}
export async function verifyPairedReceipt(key,payload,receipt,now,challenge=''){
 check(hex(key,64)&&payload.expires>now&&exact(receipt,['raw','tag'])&&typeof receipt.raw==='string'&&receipt.raw.length<=4096&&hex(receipt.tag,64));
 const mac=await crypto.subtle.importKey('raw',bytes(key),{name:'HMAC',hash:'SHA-256'},false,['verify']);
 check(await crypto.subtle.verify('HMAC',mac,bytes(receipt.tag),E.encode('dd-paired-receipt-v1\0'+receipt.raw)));
 const r=JSON.parse(receipt.raw);
 check(exact(r,['version','owner','scope','box','id','nonce','expires','status','contentType','bodyB64'])&&r.version===1&&r.owner===payload.owner&&r.scope===payload.scope&&r.box===payload.box&&r.id===payload.id&&r.nonce===payload.nonce&&r.expires===payload.expires&&Number.isInteger(r.status)&&r.status>=200&&r.status<300&&typeof r.contentType==='string'&&r.contentType.length<=128);
 const body=decode(r.bodyB64,2048);
 if(challenge){check(r.contentType.split(';')[0].trim().toLowerCase()==='application/json');const x=JSON.parse(D.decode(body));check(exact(x,['challenge'])&&x.challenge===challenge);}
 return {status:r.status,body,contentType:r.contentType};
}
