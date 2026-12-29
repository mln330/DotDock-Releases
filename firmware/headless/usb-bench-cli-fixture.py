#!/usr/bin/env python3
import contextlib
import hashlib
import io
import json
import runpy
from pathlib import Path
m = runpy.run_path(str(Path(__file__).with_name('usb-bench-cli.py')))
raw = b'{"version":2,"view_id":"planet-size-qa","title":"Planet chart","nodes":[{"type":"text","text":"Public test"}]}'
rid='a'*32
frame,digest=m['build_frame'](raw,rid)
assert frame.endswith(raw+b'\n') and digest==hashlib.sha256(raw).hexdigest()
class FakePort:
    def __init__(self,lines): self.lines=iter(lines); self.sent=[]
    def write(self,b): self.sent.append(b); return len(b)
    def read(self,size):
        if not getattr(self,'pending',b''):
            self.pending=next(self.lines,b'')
        result,self.pending=self.pending[:size],self.pending[size:]
        return result
ack=f'DDUSB1 ACK {rid} {digest} VIRTUAL_COVERAGE 153600\r\n'.encode()
assert not m['expected_ack'](ack.rstrip(b'\r\n'),rid,digest)
p=FakePort([b'non-protocol boot log\n',ack]); out=io.StringIO()
with contextlib.redirect_stdout(out): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True)==0
assert p.sent==[frame] and json.loads(out.getvalue())=={'state':'rendered','request_id':rid,'digest':digest,'virtual_pixels':153600}
p=FakePort([f'DDUSB1 ACK {rid} {"b"*64} VIRTUAL_COVERAGE 153600\n'.encode(),b'DDUSB1 ERROR RENDER\n']);out=io.StringIO()
with contextlib.redirect_stdout(out),contextlib.redirect_stderr(io.StringIO()): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True)==2
assert out.getvalue()==''
print('PASS exact UTF-8 ViewSpec and machine receipt, malformed/partial ACK rejected, logs not printed, fake port only')

# Native physical receipt is a separate, strict mode and never inflates a
# virtual frame to physical evidence (nor the reverse).
image='c'*64
physical=f'DDUSB1 ACK {rid} {digest} NATIVE_SNAPSHOT 153600 {image}\r\n'.encode()
assert m['physical_ack'](physical,rid,digest)==image
for bad in [ack, physical[:-2], physical.replace(b'153600',b'153601'), physical.replace(image.encode(),b'c'*63), physical.replace(image.encode(),b'C'*64), physical[:-2]+b' extra\n', physical.replace(digest.encode(),b'b'*64)]:
    assert m['physical_ack'](bad,rid,digest) is None
assert not m['expected_ack'](physical,rid,digest)
p=FakePort([ack,physical]);out=io.StringIO()
with contextlib.redirect_stdout(out): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True,physical=True)==0
assert p.sent==[frame] and json.loads(out.getvalue())=={'state':'rendered','request_id':rid,'digest':digest,'native_snapshot_pixels':153600,'native_snapshot_sha256':image}
p=FakePort([physical,b'DDUSB1 ERROR RENDER\n']);out=io.StringIO()
with contextlib.redirect_stdout(out),contextlib.redirect_stderr(io.StringIO()): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True)==2
assert out.getvalue()==''
print('PASS separate native snapshot protocol, seven malformed/wrong-type ACKs rejected, exact JSON')

metrics_line=f'DDUSB1 METRICS {rid} {digest} 12345 175000 90000 170000 85000 6500000 5900000 6490000 5800000\n'.encode()
metrics=m['physical_metrics'](metrics_line,rid,digest)
assert metrics and metrics['render_wall_us']==12345 and metrics['psram_free_after']==6490000
for bad in (metrics_line[:-1],metrics_line.replace(b'12345',b'0'),metrics_line.replace(b'12345',b'5000000'),metrics_line.replace(b'90000',b'99999999'),metrics_line.replace(b'175000',b'100'),metrics_line.replace(b'12345',b'012345'),metrics_line.replace(b'12345',b'-1'),metrics_line.replace(digest.encode(),b'b'*64),metrics_line[:-1]+b' 1\n'):
    assert m['physical_metrics'](bad,rid,digest) is None
p=FakePort([metrics_line,physical]);out=io.StringIO()
with contextlib.redirect_stdout(out): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True,physical=True,metrics=True)==0
assert json.loads(out.getvalue())['runtime_metrics']==metrics and p.sent==[frame]
for lines in ([physical], [metrics_line,metrics_line,physical], [metrics_line.replace(digest.encode(),b'b'*64),physical]):
    p=FakePort(lines);out=io.StringIO()
    with contextlib.redirect_stdout(out),contextlib.redirect_stderr(io.StringIO()):
        assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True,physical=True,metrics=True)==2
    assert out.getvalue()==''
print('PASS matched physical runtime measurements, missing/duplicate/malformed rejected, no fake metrics; virtual and historical receipt unchanged')

vm=f'DDUSB1 VIRTUAL_METRICS {rid} {digest} 30000 100000 70000 85000 101000 71000 84000\n'.encode()
vmr=m['virtual_metrics'](vm,rid,digest)
assert vmr and vmr['internal_boot_min_after']==84000
for bad in [vm[:-1],vm.replace(b'30000',b'0'),vm.replace(b'30000',b'5000000'),vm.replace(b'70000',b'100001'),vm.replace(b'84000',b'86000'),vm.replace(digest.encode(),b'b'*64),metrics_line]:
    assert m['virtual_metrics'](bad,rid,digest) is None
p=FakePort([vm,ack]);out=io.StringIO()
with contextlib.redirect_stdout(out): assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True,metrics=True)==0
assert json.loads(out.getvalue())['runtime_metrics']==vmr
for lines in ([ack], [metrics_line,ack], [vm,vm,ack], [vm.replace(digest.encode(),b'b'*64),ack]):
    p=FakePort(lines);out=io.StringIO()
    with contextlib.redirect_stdout(out),contextlib.redirect_stderr(io.StringIO()):
        assert m['send'](p,frame,rid,digest,timeout=1,receipt_json=True,metrics=True)==2
    assert out.getvalue()==''
print('PASS separate virtual runtime telemetry; wrong type, missing, malformed and duplicate rejected')

# Serial may return partial frames, empty timeout reads, or multiple lines.
# A long log containing a valid-looking receipt suffix must not be accepted.
def run_chunks(chunks, *, cancel=False, physical_mode=False):
    p=FakePort(chunks); out=io.StringIO(); err=io.StringIO()
    with contextlib.redirect_stdout(out),contextlib.redirect_stderr(err):
        result=m['send'](p,frame,rid,digest,timeout=.02,receipt_json=not cancel,
                         physical=physical_mode,metrics=True,cancel=cancel)
    return result,out.getvalue(),err.getvalue(),p.sent

for width in (1,7,31,128,256):
    stream=b'boot log\r\n'+vm+ack
    chunks=[]
    for i in range(0,len(stream),width):
        chunks.extend((stream[i:i+width],b''))
    result,out,err,sent=run_chunks(chunks)
    assert result==0 and not err and json.loads(out)['runtime_metrics']==vmr and sent==[frame]

result,out,err,sent=run_chunks([b'x'*257+vm+ack])
assert result==2 and not out and 'missing' in err
result,out,err,sent=run_chunks([b'x'*1024+b'\n'+vm+ack])
assert result==0 and json.loads(out)['runtime_metrics']==vmr
result,out,err,sent=run_chunks([vm[:-1]])
assert result==2 and not out
result,out,err,sent=run_chunks([vm+vm+ack])
assert result==2 and not out and 'duplicate' in err
result,out,err,sent=run_chunks([metrics_line+physical],physical_mode=True)
assert result==0 and json.loads(out)['runtime_metrics']==metrics
cancelled=f'DDUSB1 CANCELLED {rid}\r\n'.encode()
result,out,err,sent=run_chunks([vm+ack, cancelled[:24], b'', cancelled[24:]],cancel=True)
assert result==0 and 'clear acknowledged' in out and len(sent)==2
print('PASS bounded serial line reassembly across timeouts, long log discard, coalesced receipts, and cancellation')
