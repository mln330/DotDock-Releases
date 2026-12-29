import importlib.util,json,time
from pathlib import Path
spec=importlib.util.spec_from_file_location('cli',Path(__file__).with_name('pairing-qa-cli.py'));c=importlib.util.module_from_spec(spec);spec.loader.exec_module(c)
rid='a'*32;now=1800000000000
assert c.build({'action':'begin','origin':'https://site.chatgpt.site','utc_ms':now},rid).startswith(b'DDUSB1 PAIRING ')
for cfg in [{'action':'begin','origin':'http://site.chatgpt.site','utc_ms':now},{'action':'poll','utc_ms':now,'reader':'x'},{'action':'confirm','utc_ms':now,'code':'123'},{'action':'confirm','utc_ms':True,'code':'123456'}]:
    try:c.build(cfg,rid);raise AssertionError('accepted')
    except ValueError:pass
q={'version':1,'pairId':'a'*32,'devicePublicKey':'04'+'b'*128,'expires':now+300000}
assert c.receipt(('DDPAIR1 '+rid+' waiting_owner '+json.dumps(q)+'\n').encode(),rid)['offer']==q
assert c.receipt(('DDPAIR1 '+rid+' compare 123456\n').encode(),rid)=={'state':'compare','code':'123456'}
assert c.receipt(('DDPAIR1 '+rid+' active\n').encode(),rid)=={'state':'active'}
assert c.receipt(b'DDPAIR1 wrong active\n',rid) is None
assert c.build({'action':'request','sample':2,'utc_ms':now},rid).startswith(b'DDUSB1 PAIRING ')
assert c.receipt(('DDPAIR1 '+rid+' requested '+'b'*32+' '+'c'*32+'\n').encode(),rid)['request_id']=='c'*32
assert c.receipt(('DDPAIR1 '+rid+' fetched '+'c'*32+' 2 '+'d'*64+'\n').encode(),rid)['digest']=='d'*64
try:c.receipt(('DDPAIR1 '+rid+' active secret\n').encode(),rid);raise AssertionError('accepted')
except ValueError:pass
# Actual device public offer can exceed generic 256-byte serial frame bound.
class Port:
    def __init__(self,data):self.data=data;self.timeout=0
    def read(self,n):data,self.data=self.data[:19],self.data[19:];return data
offer=('DDPAIR1 '+rid+' waiting_owner '+json.dumps(q)+'\r\n').encode()
assert 256<len(offer)<=512
test=Port(b'x'*513+b'\n'+offer)
assert next(c.bench.SerialLines(test,max_line=512).until(time.monotonic()+1))==offer
print('PASS bounded native pairing QA CLI: public offer, explicit code and exact ID; rejects unknown fields and malformed receipts')
