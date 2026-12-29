"""Replay real touchscreen input against the native 320x480 renderer; no network."""
import os,pathlib,subprocess,sys,concurrent.futures
sim=pathlib.Path(sys.argv[1]).resolve();out=pathlib.Path(sys.argv[2]).resolve();out.mkdir(exist_ok=True,parents=True)
scenarios={
'home':([],1700),'listening':(['--tap','160,364@900'],1700),
'confirm':(['--tap','160,364@800'],2500),
'queued':(['--tap','160,364@800','--tap','160,364@2400'],3200),
'private':(['--tap','160,364@800','--tap','160,364@2400'],5400),
'reply':(['--tap','160,364@800','--tap','160,364@2400','--tap','160,364@5800'],6700),
'apps':(['--tap','125,450@800'],1700),
'cost':(['--tap','125,450@800','--tap','160,204@1500','--tap','235,351@2200'],3000),
'generated':(['--tap','125,450@800','--tap','160,364@1500'],2500),
'generated-scroll':(['--tap','125,450@800','--tap','160,364@1500','--swipe','160,385,160,200@2300'],3700),
'focus':(['--tap','125,450@800','--tap','160,284@1500'],2500),
'updates':(['--tap','160,364@800','--tap','160,364@2400','--tap','196,450@5800'],6700),
'settings':(['--tap','270,450@800'],1700),
'offline':(['--tap','270,450@800','--tap','160,270@1500','--tap','50,450@2200','--tap','160,364@2900','--tap','160,364@4700'],7800),
'expired':(['--tap','270,450@800','--tap','160,270@1500','--tap','160,270@2200','--tap','160,270@2900','--tap','50,450@3600','--tap','160,364@4300','--tap','160,364@6100'],9200),
}
def run(item):
 name,(touches,duration)=item;cmd=[str(sim),'--headless','--http-port','0','--shape','rect','--panel','lcd','--data-dir',f'/tmp/dotdock-v2-{name}','--exit-after-ms',str(duration),'--screenshot',str(out/(name+'.png')),*touches]
 p=subprocess.run(cmd,env=dict(os.environ,SDL_AUDIODRIVER='dummy'),stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=30);(out/(name+'.log')).write_bytes(p.stdout)
 if p.returncode or not(out/(name+'.png')).exists():raise RuntimeError(name+': native replay failed')
 return name
with concurrent.futures.ThreadPoolExecutor(max_workers=3) as pool:
 for name in pool.map(run,scenarios.items()):print('PASS native capture '+name,flush=True)
