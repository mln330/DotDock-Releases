"""Uses upstream CLI pairing/upload/open and real simulator scene runtime.
No model network: fake_openai.py produces deterministic tool calls locally.
Run from repo root: python dotdock/test_local_apps.py build/sim/wisp_sim
"""
import importlib.util,json,pathlib,subprocess,sys,time
ROOT=pathlib.Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('smoke',ROOT/'tests/smoke/sim_smoke.py')
s=importlib.util.module_from_spec(spec);spec.loader.exec_module(s)
s.TIMEOUT_S=40
run=ROOT/'dotdock'/('demo-test-output'+(('-'+sys.argv[2]) if len(sys.argv)>2 else ''));run.mkdir(exist_ok=True)
script=run/'model-script.json'
script.write_text(json.dumps({'steps':[
 {'tool_calls':[{'name':'tools_find','arguments':{'query':'material'}}]},
 {'tool_calls':[{'name':'tools_call','arguments':{'name':'maker_material.cost','args':{'grams':235,'price_per_kg':24}}}]},
 {'text':'<say>The material costs $5.64.</say> Synthetic workshop calculation completed.'}]}))
rig=s.AgentRig(pathlib.Path(sys.argv[1]).resolve(),run,'run',script,extra_args=['--shape','rect','--panel','lcd'])
try:
 sim=rig.sim
 for name,ref in [('maker_print','advance'),('maker_material','add'),('maker_timer','start')]:
  proc=subprocess.Popen([sys.executable,str(ROOT/'tools/wisp_scene.py'),'--host',f'127.0.0.1:{rig.port}','--config-dir',str(run/'pair-config'),'push',str(ROOT/'dotdock/scenes'/name),'--open'],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE)
  # CLI has its own pairing token, deliberately exercise normal first pairing.
  if name=='maker_print':
   errors=[];asked=s.read_until(proc.stderr,'配对码',40,errors)
   s.expect(asked.wait(40),'CLI did not request pairing')
   code=s.debug(sim,'pair-code','pair-code=').split('=',1)[1]
   out,_=proc.communicate((code+'\n').encode(),timeout=40)
  else:
   out,err=proc.communicate(timeout=40)
  s.expect(proc.returncode==0 and b'running' in out,f'CLI upload/open failed {name}: {out!r}')
  s.click(sim,ref)
  time.sleep(0.3) # allow queued reactive UI updates to render
  shot=run/(name+'.png')
  s.expect(s.debug(sim,'screenshot '+str(shot),'screenshot=')=='screenshot=ok','screenshot failed')
  print(name+': CLI push/open + touch callback + screenshot passed',flush=True)
 # Explicit local App Studio route only; personal Dot entry must fail closed.
 mark=len(sim.lines)
 s.expect('Dot pairing required' in s.debug(sim,'voice-text synthetic private request','voice-text='),'unpaired voice must fail closed')
 s.api_json(rig.port,'POST','/agent/messages',{'text':'App Studio: Calculate 235 grams at 24 dollars per kilogram'},status=202)
 s.log_order(sim,mark,[('agent','tool tools.find ok'),('agent','tool tools.call ok')])
 s.wait_log_prefix(sim,'agent','turn 1 end done',mark,s.TURN_TIMEOUT_S)
 history=s.api_json(rig.port,'GET','/agent/conversation')
 (run/'conversation.json').write_text(json.dumps(history,indent=2))
 results=[m for m in history['messages'] if m['role']=='tool' and m.get('name')=='tools.call']
 s.expect(results and results[-1]['ok'] and '5.64' in results[-1]['result'],'Actual tool result missing expected cost: '+str(results))
 print('Explicit App Studio -> local SSE mock -> tools_find -> tools_call -> local scene tool -> reply passed',flush=True)
 rig.check_no_key()
 s.stop_child(sim)
finally:
 for child,name in ((rig.sim,'simulator.log'),(rig.fake,'mock-model.log')):
  if child:
   out,err=child.output();(run/name).write_text(out+'\nSTDERR\n'+err)
 rig.kill()
