import re
from pathlib import Path
root=Path(__file__).parent
modules={}
output=[]
def pack(path):
 path=path.resolve()
 if path in modules:return modules[path]
 s=path.read_text()
 imports={}
 if path.name=='pair-ui.mjs':
  names=re.findall(r'^export const (\w+)',s,re.M);s=re.sub(r'^export const ','const ',s,flags=re.M);name='__durable_m'+str(len(modules));modules[path]=name;output.append(f'const {name}=(()=>{{\n{s}\nreturn {{{",".join(names)}}};\n}})();');return name
 for m in re.finditer(r"import\s*\{([^}]+)\}\s*from\s*['\"]([^'\"]+)['\"];?",s):
  dep=pack(path.parent/m.group(2)); imports[m.group(0)]="const {"+m.group(1)+"}="+dep+";"
 for old,new in imports.items():s=s.replace(old,new)
 names=[]
 def decl(m):names.append(m.group(2));return m.group(1)+m.group(2)
 s=re.sub(r'\bexport\s+((?:async\s+)?function\s+|class\s+|const\s+)([\w$]+)',decl,s)
 def expl(m):names.extend(n.strip() for n in m.group(1).split(','));return ''
 s=re.sub(r'\bexport\s*\{([^}]+)\}\s*;?',expl,s)
 if path.name=='entry.mjs':
  assert 'export default' in s
  output.append(s);return ''
 name='__durable_m'+str(len(modules));modules[path]=name
 assert 'import ' not in s or True
 output.append(f'const {name}=(()=>{{\n{s}\nreturn {{{",".join(dict.fromkeys(names))}}};\n}})();')
 return name
pack(root/'entry.mjs')
(root.parent/'dist/server/index.js').write_text('\n'.join(output))
