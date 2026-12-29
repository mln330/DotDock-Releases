import pathlib,sys,time,io,json
sys.path.insert(0,str(pathlib.Path(__file__).parent))
from sealed_receiver import Binding, OneShot, GrantError
from durable_worker import Worker
from cryptography.hazmat.primitives.asymmetric import ec
now=1800000000000
mk=lambda expiry:Binding('https://fixture-only.chatgpt.site','a'*32,'b'*64,'c'*32,3,'d'*32,expiry)
key=ec.generate_private_key(ec.SECP256R1())
for delay,ok in [(120000,True),(300000,True),(300001,False),(0,False),(-1,False)]:
 try:OneShot(mk(now+delay),key,lambda:now);result=True
 except GrantError:result=False
 assert result==ok
class Mock:
 context=Worker.context
 origin='https://fixture-only.chatgpt.site'
 def __init__(self,remaining):self.remaining=remaining
 def sign(self,fields):return 'mock'
 def call(self,path,a):
  assert path=='context'
  return io.BytesIO(json.dumps(dict(box=a['box'],request_id=a['request_id'],owner='b'*64,scope='a'*32,grant='d'*32,revision=3,expires=int(time.time()*1000)+self.remaining,state='uploaded')).encode())
for delay,ok in [(120000,True),(109000,True),(299000,True),(300500,False),(-1,False)]:
 try:Mock(delay).context('c'*32,'e'*32);result=True
 except ValueError:result=False
 assert result==ok,(delay,result)
print('PASS exact Python sealed receiver/context cap, old and v2 remaining lease, expiry rejection; no model/network')
# Exact _claim_bound implementation: cancel while model initialization blocks,
# before local transcription. The mock isolates the new guard; previous
# cryptographic one-use receiver remains exercised in gateway fixture.
import durable_worker as dw
from durable_worker import RequestBinding
b=RequestBinding('https://fixture-only.chatgpt.site','a'*32,'b'*64,'c'*32,3,'d'*32,int(time.time()*1000)+109000,'e'*32)
plain=bytearray(b'x'*3244)
class ClaimResponse(io.BytesIO):
 status=200
 def __init__(self):
  super().__init__(b'c'*(3244+16))
  self.headers={'x-dd-length':'3244','Content-Type':'application/octet-stream','x-dd-box':b.device,'x-dd-request':b.request,'x-dd-grant':b.grant,'x-dd-scope':b.scope,'x-dd-owner':b.owner,'x-dd-expires':str(b.expires),'x-dd-revision':str(b.revision),'x-dd-epk':'04'+'a'*128,'x-dd-iv':'0'*24}
class MockShot:
 def __init__(self,*args):pass
 def receive(self,*args):return plain
class Pending:
 def __init__(self):self.revoked=False;self.transcribed=False
 def result(self):self.revoked=True;return self
 def transcribe(self,data):self.transcribed=True;raise AssertionError('must not transcribe after cancel')
pending=Pending()
class ClaimWorker:
 origin=b.origin;pk=None
 _claim_bound=Worker._claim_bound
 def sign(self,parts):return 'synthetic-fixture-only'
 def call(self,path,a):assert path=='claim';return ClaimResponse()
 def active(self,binding):assert binding==b;return not pending.revoked
original=dw.OneShot
try:
 dw.OneShot=MockShot
 try:ClaimWorker()._claim_bound(b,pending);raise AssertionError('must fail closed')
 except ValueError as e:assert str(e)=='revoked'
 assert not pending.transcribed and not any(plain)
finally:dw.OneShot=original
print('PASS canceled while model init blocks -> no ASR starts, plaintext wiped, no live worker calls')
