// Synthetic-only owner setup page. The QR fragment holds ONLY public offer
// fields, never a key/token. The page cannot accept on behalf of the owner.
// Deployment stays off until Site identity injection and CSRF gates verified.
import {pairingMcp,pairingEnabled} from './pairing-routes.mjs';
const E=new TextEncoder(),exact=(x,k)=>x&&typeof x==='object'&&!Array.isArray(x)&&Object.keys(x).sort().join(',')===k.slice().sort().join(',');
const hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[0-9a-f]+$/.test(s);
export function ownerPairingWebEnabled(env,c){return pairingEnabled(env,c)&&env.DD_PAIR_OWNER_WEB_QA==='synthetic'&&env.DD_PAIR_EVENT_MODE===undefined;}
// Browser data is untrusted: the compact QR has 1 version byte, 16 public
// ID bytes, 65 public P-256 key bytes and 6 big-endian expiry bytes.
export function decodeCompactOffer(s){
 if(typeof s!=='string'||s.length!==118||!/^[A-Za-z0-9_-]+$/.test(s))throw Error('offer');
 const raw=atob(s.replace(/-/g,'+').replace(/_/g,'/')+'==');
 if(raw.length!==88||raw.charCodeAt(0)!==1||raw.charCodeAt(17)!==4)throw Error('offer');
 const b=Uint8Array.from(raw,x=>x.charCodeAt(0));const toHex=v=>Array.from(v,x=>x.toString(16).padStart(2,'0')).join('');let expires=0;
 for(const x of b.slice(82))expires=expires*256+x;
 if(!Number.isSafeInteger(expires)||expires<1600000000000)throw Error('offer');
 // Reject noncanonical alternative base64 encodings.
 if(btoa(raw).replace(/=+$/,'').replace(/\+/g,'-').replace(/\//g,'_')!==s)throw Error('offer');
 return {version:1,pairId:toHex(b.slice(1,17)),devicePublicKey:toHex(b.slice(17,82)),expires};
}
const headers={'Content-Type':'application/json','Cache-Control':'no-store','X-Content-Type-Options':'nosniff','Referrer-Policy':'no-referrer'};
const json=(x,code=200)=>new Response(JSON.stringify(x),{status:code,headers});
const fail=(code=403)=>json({error:'denied'},code);
const page=(nonce)=>`<!doctype html><html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>DotDock secure test pairing</title><style nonce="${nonce}">body{margin:0;padding:30px;background:#182129;color:#eef3f7;font:17px system-ui}main{max-width:420px;margin:auto}h1{font-size:29px}p{line-height:1.5;color:#ccd7dc}strong{color:#fff}button{display:block;width:100%;min-height:52px;margin:14px 0;padding:12px;border:0;border-radius:12px;background:#70c7b4;color:#142222;font:600 17px system-ui}button:disabled{opacity:.45}#code{font:700 38px monospace;letter-spacing:.13em;text-align:center;color:#aaf0da}#status{min-height:50px}button.secondary{background:#34434e;color:#fff}</style></head><body><main><h1>Link DotDock test device</h1><p>Temporary synthetic test only. No account data or voice will be linked.</p><p id="status" role="status">Checking public device offer…</p><p id="code" aria-live="polite"></p><button id="begin" disabled>Start test pairing</button><button id="confirm" disabled>Both codes match</button><button id="cancel" class="secondary" disabled>Revoke test link</button><p>Compare the six digits shown on DotDock with those shown here. Confirm on both screens only if they match.</p></main><script nonce="${nonce}">
'use strict';
const by=id=>document.getElementById(id),begin=by('begin'),confirm=by('confirm'),cancel=by('cancel'),status=by('status'),code=by('code');
let offer=location.hash.startsWith('#dd1=')?location.hash.slice(5):'',pair='',sas='',expires=0,busy=false;
history.replaceState(null,'',location.pathname);
const lock=()=>{busy=true;begin.disabled=confirm.disabled=cancel.disabled=true;};
function display(s){status.textContent=s;}
async function post(op,value){const r=await fetch('/pair/'+op,{method:'POST',credentials:'same-origin',redirect:'error',headers:{'Content-Type':'application/json'},body:JSON.stringify(value)});if(!r.ok)throw Error('denied');return r.json();}
if(/^[A-Za-z0-9_-]{118}$/.test(offer)){begin.disabled=false;display('Device offer ready. Start only if you are holding that device.');}else display('Invalid offer. Scan the QR on DotDock again.');
begin.onclick=async()=>{if(busy||begin.disabled)return;lock();try{const r=await post('begin',{offer});offer='';if(!/^[a-f0-9]{32}$/.test(r.pair_id)||!/^\\d{6}$/.test(r.compare_code)||!Number.isSafeInteger(r.expires)||Date.now()>=r.expires)throw Error('denied');pair=r.pair_id;sas=r.compare_code;expires=r.expires;code.textContent=sas;display('Compare the code on your DotDock.');busy=false;confirm.disabled=cancel.disabled=false;}catch{offer='';display('Could not start. Scan a fresh device offer.');busy=false;}};
confirm.onclick=async()=>{if(busy||confirm.disabled||!pair||!sas||Date.now()>=expires)return;lock();try{const r=await post('confirm',{pair_id:pair,code:sas});sas='';code.textContent='';if(r.phase!=='pending'&&r.phase!=='active')throw Error('denied');display(r.phase==='active'?'Both parties confirmed. Synthetic test link active.':'Owner confirmed. Finish confirmation on DotDock.');busy=false;cancel.disabled=false;}catch{sas='';code.textContent='';display('Confirmation failed. Revoke and try again.');busy=false;cancel.disabled=false;}};
cancel.onclick=async()=>{if(busy||cancel.disabled||!pair)return;lock();try{const r=await post('revoke',{pair_id:pair});if(r.phase!=='revoked')throw Error('denied');pair=sas='';code.textContent='';display('Test link revoked.');}catch{display('Could not revoke; contact the test operator.');busy=false;cancel.disabled=false;}};
setInterval(()=>{if(expires&&Date.now()>=expires&&sas){sas='';code.textContent='';confirm.disabled=true;display('Offer expired. Revoke and scan a fresh QR.');}},1000);
</script></body></html>`;
export async function ownerPairingWeb(req,env,c,owner,readBody,now){
 if(!ownerPairingWebEnabled(env,c)||!hex(owner,64)||owner!==c.owner)return fail(401);
 const u=new URL(req.url);if(u.origin!==c.origin||u.search)return fail();
 if(req.method==='GET'&&u.pathname==='/pair'){
  const n=crypto.getRandomValues(new Uint8Array(16)),nonce=btoa(String.fromCharCode(...n));
  return new Response(page(nonce),{headers:{...headers,'Content-Type':'text/html; charset=utf-8','Content-Security-Policy':"default-src 'none'; script-src 'nonce-"+nonce+"'; style-src 'nonce-"+nonce+"'; connect-src 'self'; base-uri 'none'; frame-ancestors 'none'; form-action 'none'"}});
 }
 // Explicit same-origin browser POST only. The authenticated provider principal
 // is separate from this CSRF guard. No GET mutation or automatic confirmation.
 if(req.method!=='POST'||req.headers.get('origin')!==c.origin||(req.headers.has('sec-fetch-site')&&req.headers.get('sec-fetch-site')!=='same-origin'))return fail();
 try{let a=await readBody(req,512);let name;
  if(u.pathname==='/pair/begin'&&exact(a,['offer'])){a={offer:decodeCompactOffer(a.offer)};name='begin_synthetic_pairing';}
  else if(u.pathname==='/pair/confirm'&&exact(a,['pair_id','code']))name='confirm_synthetic_pairing';
  else if(u.pathname==='/pair/revoke'&&exact(a,['pair_id']))name='revoke_synthetic_pairing';
  else return fail();
  return json(await pairingMcp(env,c,owner,name,a,now));
 }catch{return fail();}
}
