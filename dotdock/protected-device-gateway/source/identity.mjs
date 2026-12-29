const E=new TextEncoder(),hex=(s,n)=>typeof s==='string'&&s.length===n&&/^[a-f0-9]+$/.test(s),bytes=s=>Uint8Array.from(s.match(/../g),x=>parseInt(x,16)),hx=b=>Array.from(new Uint8Array(b),v=>v.toString(16).padStart(2,'0')).join('');
export async function ownerScope(id,secret,origin){
 if(typeof id!=='string'||!id.length||id.length>256||/[\x00-\x1f\x7f]/.test(id)||!hex(secret,64))throw Error('denied');
 const k=await crypto.subtle.importKey('raw',bytes(secret),{name:'HMAC',hash:'SHA-256'},false,['sign']);
 return hx(await crypto.subtle.sign('HMAC',k,E.encode(JSON.stringify(['dotdock/durable/owner/v1',origin,id]))))
}
// These identity headers are provided by the documented Sites dispatch layer.
// Never use this adapter on arbitrary direct HTTP infrastructure.
export async function platformPrincipal(req,env,bootstrap=false){
 const id=req.headers.get('oai-authenticated-user-id'),email=req.headers.get('oai-authenticated-user-email');
 if(!id||id.length>256||/[\x00-\x1f\x7f]/.test(id)||typeof env.DD_OWNER_EMAIL!=='string'||!env.DD_OWNER_EMAIL)return null;
 if(bootstrap?email!==env.DD_OWNER_EMAIL:email!==null&&email!==env.DD_OWNER_EMAIL)return null;
 const scoped=await ownerScope(id,env.DD_OWNER_SECRET,env.DD_ORIGIN);
 if(bootstrap||hex(env.DD_OWNER_SCOPE,64)&&scoped===env.DD_OWNER_SCOPE)return {verified:true,subject:id,owner:scoped};
 return null
}
