# Run the exact candidate method with mock HTTPS responses; not a live worker.
import ast, json, io, secrets, time, pathlib, re
tree=ast.parse(pathlib.Path(__file__).with_name('durable_worker.py').read_text())
cls=next(x for x in tree.body if isinstance(x,ast.ClassDef) and x.name=='Worker')
method=next(x for x in cls.body if isinstance(x,ast.FunctionDef) and x.name=='wait_ready')
module=ast.fix_missing_locations(ast.Module(body=[method],type_ignores=[]))
ns=dict(json=json,secrets=secrets,millis=lambda:int(time.time()*1000),
        hexstr=lambda s,n: isinstance(s,str) and len(s)==n and bool(re.fullmatch('[0-9a-f]+',s)))
exec(compile(module,'<exact wait_ready>','exec'),ns)
class MockWorker:
 origin='https://fixture-only.chatgpt.site'
 wait_ready=ns['wait_ready']
 def __init__(self,reply):self.reply=iter(reply);self.calls=[]
 def sign(self,x):return 'mock-fake-sig'
 def call(self,path,body):
  self.calls.append((path,body));val=next(self.reply)
  if isinstance(val,Exception):raise val
  return io.BytesIO(json.dumps(val).encode())
box='a'*32;req='b'*32
for seq,success,n in [([{'state':'ready'}],True,1),([{'state':'waiting'},{'state':'ready'}],True,2),([{'state':'waiting'},{'state':'timed_out'}],False,2),([{'state':'waiting'},{'state':'waiting'},{'state':'ready'}],True,3),([{'state':'waiting'},{'state':'waiting'},{'state':'waiting'}],False,3),([ValueError('http')],False,1),([{'state':'unknown'}],False,1)]:
 w=MockWorker(seq)
 try:w.wait_ready(box,req);actual=True
 except ValueError:actual=False
 assert actual==success and len(w.calls)==n,(seq,w.calls)
 assert all(p=='wait' and b['box']==box and b['request_id']==req and set(b)=={'box','request_id','ts','nonce','proof'} for p,b in w.calls)
 assert len({b['nonce'] for _,b in w.calls})==n
w=MockWorker([])
try:w.wait_ready('bad',req);raise AssertionError()
except ValueError:pass
assert not w.calls
print('PASS exact worker wait logic, three bounded calls max, fresh nonces, no alternate claim or retry after denied HTTP, precise binding')
