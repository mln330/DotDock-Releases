"""Local synthetic exact-worker tests. No Site, audio, credentials or model."""
import contextlib, hashlib, io, time
from types import SimpleNamespace
from unittest.mock import patch
import durable_worker as d
box='a'*32;req='b'*32
def binding(expires=None):
    return SimpleNamespace(device=box,request=req,expires=expires or d.millis()+60000)
class Fake:
    spoken_answers=False
    def claim_bound(self,box_,req_,prewake):
        assert (box_,req_)==(box,req)
        return {'recognized':True},binding()
    def audio(self,*a,**k): raise AssertionError('TTS forbidden')
def duplex(messages,w):
    with patch.object(d,'read_message',side_effect=messages),contextlib.redirect_stdout(io.StringIO()):
        return d.duplex(w,True)
def reject(messages,w):
    try:duplex(messages,w)
    except ValueError:return
    raise AssertionError('unexpected acceptance')
first={'box':box,'request_id':req}
second={**first,'visual_only':True}
assert duplex([first,second],Fake())=={'visual_only':True}
for a in ({**second,'box':'f'*32},{**second,'request_id':'f'*32},{**second,'visual_only':False},{**second,'spoken':'not allowed'}):
    reject([first,a],Fake())
w=Fake();w.spoken_answers=True;reject([first,second],w)
class OffAudio:
    def context(self,b,r):
        self.spoken_answers=False
        return binding(),'claimed'
with patch.object(d,'speak',side_effect=AssertionError('TTS forbidden')):
    try:d.Worker.audio(OffAudio(),box,req,'Synthetic',hashlib.sha256(b'Synthetic').hexdigest())
    except ValueError:pass
    else:raise AssertionError('legacy handoff must not synthesize')
print('PASS exact visual-only duplex handoff, binding/false/mixed/default rejection; old audio command cannot synthesize when off')
