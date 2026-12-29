#!/usr/bin/env python3
"""Reproduce an ABI-safe v21 incremental target link using an existing pinned ESP-IDF build."""
from pathlib import Path
import subprocess as sp, sys, json, shlex, shutil, argparse, re
p=argparse.ArgumentParser()
p.add_argument('--build',required=True,type=Path);p.add_argument('--overlay',required=True,type=Path);p.add_argument('--calc',required=True,type=Path);p.add_argument('--output',required=True,type=Path)
a=p.parse_args()
b,o,c,d=(x.resolve() for x in (a.build,a.overlay,a.calc,a.output));d.mkdir(parents=True,exist_ok=True)
cc=json.loads((b/'compile_commands.json').read_text())
ninja=re.search(r'^CMAKE_MAKE_PROGRAM:FILEPATH=(.+)$',(b/'CMakeCache.txt').read_text(),re.M)[1]
dep=sp.check_output([ninja,'-t','deps'],cwd=b,text=True)
dependents=[];current=''
for line in dep.splitlines():
 if line and not line[0].isspace():current=line.split(':',1)[0]
 if re.search(r'/wisp/shell/dotdock_(home|scene)\.hpp$',line.strip()):
  dependents.append(current)
dependents=sorted(set(dependents));print('ABI-dependent objects:',dependents,flush=True)
names={Path(path).name.removesuffix('.obj') for path in dependents}
assert names=={'dotdock_home.cpp','dotdock_scene.cpp','home.cpp','shell.cpp'},names
new=[]
for name in sorted(names|{'dotdock_calc.cpp'}):
 entry=next(x for x in cc if Path(x['file']).name==(name if name!='dotdock_calc.cpp' else 'dotdock_scene.cpp') and '/wisp_shell/' in x['file'])
 cmd=shlex.split(entry['command']);src=Path(entry['file']);out=d/(name+'.obj')
 new_src=(o/name if name in {'dotdock_home.cpp','dotdock_scene.cpp'} else c if name=='dotdock_calc.cpp' else src)
 cmd[1:1]=['-I'+str(o/'include')]
 cmd[cmd.index('-o')+1]=str(out);cmd[cmd.index('-c')+1]=str(new_src)
 print('Compile',name,flush=True)
 sp.run(cmd,cwd=b,check=True,stdout=sp.DEVNULL);new.append(out)
lib=d/'libwisp_shell.a'
shutil.copyfile(b/'esp-idf/wisp_shell/libwisp_shell.a',lib)
compiler=Path(shlex.split(entry['command'])[0])
ar=compiler.with_name('xtensa-esp-elf-ar')
sp.run([ar,'r',lib,*new],check=True)
command=sp.check_output([ninja,'-t','commands','wisp.elf'],cwd=b,text=True).splitlines()[-1]
assert command.count(' -o wisp.elf ')==1 and ' -Wl,--Map=' in command
command=command.replace(' -o wisp.elf ',f' -o {shlex.quote(str(d/"wisp.elf"))} ').replace(str(b/'wisp.map'),str(d/'wisp.map')).replace('esp-idf/wisp_shell/libwisp_shell.a',str(lib))
command=command.split(' && cd ',1)[0]
if command.endswith(' && :'):command=command[:-5]
print('Link target with original build libs and rebuilt ABI dependents',flush=True)
sp.run(command,cwd=b,shell=True,check=True)
size=compiler.with_name('xtensa-esp-elf-size')
for name in [b/'wisp.elf',d/'wisp.elf']:
 print(name,flush=True);sp.run([size,'-A',name],check=True)
print('PASS linked exact supplied native overlay on ESP32-S3 pinned IDF configuration, no physical device tested',flush=True)
