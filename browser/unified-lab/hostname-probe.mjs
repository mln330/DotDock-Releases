// Deliberately non-activating, narrowly timed hostname discovery only.
// Reuses the exact already-owner-bound status MCP principal check.
function ddHostProbeCfg(env,now=Date.now()){
 const id=env.DD_CALLBACK_PROBE_ID,end=Number(env.DD_CALLBACK_PROBE_EXPIRES_MS);
 return env.DD_CALLBACK_PROBE==='enabled'&&typeof id==='string'&&/^[a-f0-9]{32}$/.test(id)&&Number.isSafeInteger(end)&&end>now&&end-now<=300000?{id,end}:null;
}
function ddHostProbeClearCfg(env,now=Date.now()){
 const id=env.DD_CALLBACK_PROBE_CLEAR_ID,end=Number(env.DD_CALLBACK_PROBE_CLEAR_EXPIRES_MS);
 return env.DD_CALLBACK_PROBE_CLEAR==='enabled'&&typeof id==='string'&&/^[a-f0-9]{32}$/.test(id)&&Number.isSafeInteger(end)&&end>now&&end-now<=300000?{id,end}:null;
}
const ddHostProbeSpecs=[
 {name:'get_commission_hostname_probe',description:'Read only the hostname observed in temporary authenticated events/subscribe commissioning. Never verifies or activates a callback.',inputSchema:{type:'object',properties:{},additionalProperties:false}},
 {name:'clear_commission_hostname_probe',description:'Delete this exact owner-only temporary hostname probe row.',inputSchema:{type:'object',properties:{},additionalProperties:false}}
];
async function ddObserveHost(env,c,h,p){
 const cfg=ddHostProbeCfg(env),now=Date.now();if(!cfg||c.mode!=='enabled')return;
 // Validate event schema, then discard URL path/query and secret immediately.
 if(!keys(p,['name','arguments','delivery'],['cursor','_meta','ttlMs'])||!validMeta(p._meta)||p.name!=='dotdock.request_ready'||!keys(p.arguments,[])||!(p.cursor===null||p.cursor===undefined)||!keys(p.delivery,['mode','url','secret'])||p.delivery.mode!=='webhook')return;
 const {url,secret}=p.delivery;
 if(typeof url!=='string'||url.length>2048||/[\x00-\x20\x7f\\]/.test(url)||typeof secret!=='string'||!/^whsec_[A-Za-z0-9+/]+={0,2}$/.test(secret))return;
 try{
  const b=atob(secret.slice(6));if(b.length<24||b.length>64||btoa(b)!==secret.slice(6))return;
  const u=new URL(url);
  if(u.protocol!=='https:'||u.username||u.password||u.hash||(u.port&&u.port!=='443')||! /^(?=.{1,253}$)(?:[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?\.)+[a-z](?:[a-z0-9-]{0,61}[a-z0-9])?$/.test(u.hostname))return;
  await env.DB.prepare('DELETE FROM dd_hostname_probes WHERE owner_hash=? AND expires_ms<=?').bind(h,now).run();
  await env.DB.prepare('INSERT OR IGNORE INTO dd_hostname_probes(probe_id,owner_hash,callback_host,observed_ms,expires_ms) VALUES(?,?,?,?,?)').bind(cfg.id,h,u.hostname,now,cfg.end).run();
 }catch{} // Never emit raw params or secrets.
}
async function ddReadHostProbe(env,c,h,clear){
 const cfg=ddHostProbeCfg(env),now=Date.now();if(c.mode!=='enabled')return {state:'disabled'};
 if(clear){
  const purge=ddHostProbeClearCfg(env)??cfg;if(!purge)return {state:'disabled'};
  const deletion=await env.DB.prepare('DELETE FROM dd_hostname_probes WHERE probe_id=? AND owner_hash=?').bind(purge.id,h).run();
  return {state:'cleared',deleted:deletion.meta.changes};
 }
 if(!cfg)return {state:'disabled'};
 const r=await env.DB.prepare('SELECT callback_host,observed_ms,expires_ms FROM dd_hostname_probes WHERE probe_id=? AND owner_hash=? AND expires_ms>?').bind(cfg.id,h,now).first();
 return r?{state:'observed',hostname:r.callback_host,observed_ms:r.observed_ms,expires_ms:r.expires_ms,provenance:'authenticated_owner_events_subscribe',verified:false,subscription_active:false}:{state:'empty',verified:false,subscription_active:false}
}
