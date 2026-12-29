"""Surgical patch for exact v25 generated worker; no UI/WASM regeneration."""
from pathlib import Path
base=Path(__file__).resolve().parent
status=base/'status-worker.mjs'
source=status.read_text()
p=base.parent/'dist/server/index.js'
compiled=p.read_text()
assert compiled.count(source.strip())==1, 'unexpected status worker in v25'
code=(base/'hostname-probe.mjs').read_text()
s=source.replace('statusSpecs.some(s=>s.name===name);','(statusSpecs.some(s=>s.name===name)||ddHostProbeSpecs.some(s=>s.name===name));')
s=s.replace("  return err(id,-32015,'Event callback transport is not commissioned');","  if(q.method==='events/subscribe'&&ddHostProbeCfg(env))await ddObserveHost(env,c,h,q.params);\n  return err(id,-32015,'Event callback transport is not commissioned');")
s=s.replace('...statusSpecs]});}','...statusSpecs,...(ddHostProbeCfg(env)&&c.mode===\'enabled\'?ddHostProbeSpecs:[])]});}')
s=s.replace("try{if(c.mode==='bootstrap'&&name","try{if(ddHostProbeSpecs.some(s=>s.name===name)&&keys(a,[]))return rpc(id,result(await ddReadHostProbe(env,c,h,name==='clear_commission_hostname_probe')));if(c.mode==='bootstrap'&&name")
assert 'ddObserveHost(env,c,h,q.params)' in s and "await ddReadHostProbe" in s
p.write_text(compiled.replace(source.strip(),code+'\n'+s.strip()))
status.write_text(s)
build=base/'build.py'
b=build.read_text().replace("(out/'status-worker.mjs').read_text()+wrapper","(out/'hostname-probe.mjs').read_text()+'\\n'+(out/'status-worker.mjs').read_text()+wrapper")
assert b!=build.read_text()
build.write_text(b)
