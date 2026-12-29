"""Managed Dot cloud event worker; on-demand only, no host daemon or phone STT.
Only exact event-bound public-info recordings may be claimed. Keys remain in
this managed private workspace, never transmitted to phone/device/browser.
"""
import hashlib,hmac,json,os,sys,secrets,urllib.request,urllib.parse,http.client,ssl,time,select
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from dataclasses import dataclass
os.environ.update(UCX_VFS_ENABLE='n',HF_HUB_OFFLINE='1',HF_HUB_DISABLE_TELEMETRY='1')
from cryptography.hazmat.primitives import serialization
from sealed_receiver import Binding,OneShot,hexstr,millis
from voice_engine import Recognizer,speak,decode
class TimedHTTPS:
    """Single verified TLS origin, reuse the configured HTTPS proxy. No redirects
    or automatic write retry, no proxy bypass, no extra authority."""
    def __init__(self,origin):
        self.origin=origin;self.host=urllib.parse.urlsplit(origin).hostname
        proxies=urllib.request.getproxies();proxy=proxies.get('https')
        tls=ssl.create_default_context()
        if proxy and not urllib.request.proxy_bypass(self.host):
            p=urllib.parse.urlsplit(proxy)
            if p.scheme!='http' or p.username or p.password or not p.hostname:raise ValueError('unsupported proxy')
            self.conn=http.client.HTTPSConnection(p.hostname,p.port or 80,timeout=12,context=tls)
            self.conn.set_tunnel(self.host,443)
        else:self.conn=http.client.HTTPSConnection(self.host,443,timeout=12,context=tls)
    def post(self,route,data,headers):
        if route not in ('context','claim','audio','wait'):raise ValueError('route')
        start=time.perf_counter()
        self.conn.request('POST','/durable/worker/'+route,body=data,headers=headers)
        r=self.conn.getresponse()
        if r.status!=200:r.close();self.conn.close();raise ValueError('http')
        if os.getenv('DD_TIMING')=='1':print(f'TIMING HTTP {route} headers_ms={1000*(time.perf_counter()-start):.0f}',file=sys.stderr,flush=True)
        return r
    def close(self):self.conn.close()
def timed_recognizer():
    t=time.perf_counter();model=Recognizer();timing('ASR model init',t);return model
def timing(label,t):
    if os.getenv('DD_TIMING')=='1':print(f'TIMING {label} ms={1000*(time.perf_counter()-t):.0f}',file=sys.stderr,flush=True)
@dataclass(frozen=True)
class RequestBinding(Binding):
    request: str
class Worker:
    def __init__(self,cfg):
        self.stage='init';self.origin=cfg['origin'];u=urllib.parse.urlsplit(self.origin)
        if u.scheme!='https' or not u.hostname.endswith('.chatgpt.site') or u.path or u.query or u.fragment or u.username or u.password or u.port:raise ValueError('origin')
        if not hexstr(cfg['worker_key'],64) or not hexstr(cfg['worker_id'],32):raise ValueError('key')
        self.key=bytes.fromhex(cfg['worker_key']);self.pk=serialization.load_pem_private_key(cfg['recipient_private_pem'].encode(),password=None);self.http=TimedHTTPS(self.origin)
    def sign(self,parts):
        return hmac.new(self.key,'\n'.join(map(str,parts)).encode(),hashlib.sha256).hexdigest()
    def call(self,path,body):
        if path not in ('context','claim','wait'):raise ValueError('path')
        return self.http.post(path,json.dumps(body,separators=(',',':')).encode(),{'Content-Type':'application/json'})
    def wait_ready(self,box,request):
        # Exactly one event and at most three 8-second Site waits. No caller-
        # supplied duration, fallback claims, cross-request polling or daemon.
        if not hexstr(box,32) or not hexstr(request,32):raise ValueError('identifiers')
        for _ in range(3):
            t=millis();n=secrets.token_hex(16)
            a={'box':box,'request_id':request,'ts':t,'nonce':n,'proof':self.sign(['dotdock/durable/worker/wait/v1',self.origin,box,request,t,n])}
            with self.call('wait',a) as r:
                x=json.loads(r.read(129))
            if x=={'state':'ready'}:return
            if x=={'state':'timed_out'}:raise ValueError('recording not ready')
            if x!={'state':'waiting'}:raise ValueError('wait')
        raise ValueError('recording not ready')
    def context(self,box,request):
        if not hexstr(box,32) or not hexstr(request,32):raise ValueError('identifiers')
        t=millis();n=secrets.token_hex(16)
        a={'box':box,'request_id':request,'ts':t,'nonce':n,'proof':self.sign(['dotdock/durable/worker/context/v1',self.origin,box,request,t,n])}
        started=time.perf_counter()
        with self.call('context',a) as r:
            x=json.loads(r.read(2049))
        timing('HTTP context complete',started)
        if x['box']!=box or x['request_id']!=request or x['state'] not in ('uploaded','claimed') or not hexstr(x['owner'],64) or not hexstr(x['scope'],32) or not hexstr(x['grant'],32) or not isinstance(x['revision'],int) or x['revision']<3 or not millis()<x['expires']<=millis()+300000:raise ValueError('context')
        audio_required=x.get('audio_required',True)
        if not isinstance(audio_required,bool):raise ValueError('audio policy')
        self.spoken_answers=audio_required
        return RequestBinding(self.origin,x['scope'],x['owner'],box,x['revision'],x['grant'],x['expires'],request),x['state']
    def active(self,b):
        try:
            v,state=self.context(b.device,b.request);return v==b and state=='claimed'
        except Exception:return False
    def claim(self,box,request):
        result,_=self.claim_bound(box,request);return result
    def claim_bound(self,box,request,prewake=False):
        if prewake:
            self.stage='wait_capture';self.wait_ready(box,request)
        self.stage='claim_context';b,state=self.context(box,request)
        if state!='uploaded':raise ValueError('already claimed')
        # Model initialization uses only local public weights, never the recording.
        # Overlap it with the unchanged claim and mandatory revocation checks.
        with ThreadPoolExecutor(max_workers=1) as pool:
            model=pool.submit(timed_recognizer)
            return self._claim_bound(b,model),b
    def _claim_bound(self,b,model):
        box,request=b.device,b.request
        self.stage='claim_cipher';started=time.perf_counter()
        t=millis();n=secrets.token_hex(16)
        a={'request_id':request,'ts':t,'nonce':n,'proof':self.sign(['dotdock/durable/voice/claim/v1',self.origin,b.scope,b.owner,b.device,b.request,b.grant,b.expires,t,n])}
        with self.call('claim',a) as r:
            h=r.headers;ln=int(h['x-dd-length'])
            if r.status!=200 or h.get('Content-Type')!='application/octet-stream' or not 3244<=ln<=320044 or ln%2 or h.get('x-dd-box')!=box or h.get('x-dd-request')!=request or h.get('x-dd-grant')!=b.grant or h.get('x-dd-scope')!=b.scope or h.get('x-dd-owner')!=b.owner or int(h['x-dd-expires'])!=b.expires or int(h['x-dd-revision'])!=b.revision:raise ValueError('binding')
            cipher=r.read(ln+17)
            if len(cipher)!=ln+16:raise ValueError('cipher length')
            timing('HTTP claim complete',started)
            self.stage='sealed_receive';started=time.perf_counter()
            plain=OneShot(b,self.pk).receive(b,dict(grant=b.grant,epk=h['x-dd-epk'],iv=h['x-dd-iv'],length=ln),cipher,self.active)
            timing('sealed receive including guards',started)
        try:
            self.stage='asr_init';t=time.perf_counter();recognizer=model.result();timing('ASR model wait',t)
            self.stage='pre_asr_guard';
            if not self.active(b):raise ValueError('revoked')
            self.stage='asr_inference';t=time.perf_counter();text=recognizer.transcribe(plain);timing('ASR inference',t)
            self.stage='post_asr_guard'
            if not self.active(b):raise ValueError('revoked')
            # A valid claimed recording with no intelligible text is not an
            # authorization failure. Return no transcript and allow a bounded
            # retry hint on the same exact event. Never re-claim or invent speech.
            return {'box':box,'request_id':request,'recognized':bool(text),'text':text if text else None,'expires':b.expires}
        finally:plain[:]=b'\0'*len(plain)
    def audio(self,box,request,spoken,expected,exact_binding=None):
        self.stage='audio_context';b,state=self.context(box,request)
        if not getattr(self,'spoken_answers',True) or state!='claimed' or (exact_binding is not None and b!=exact_binding) or not isinstance(spoken,str) or not 0<len(spoken.encode('utf-8'))<=160 or hashlib.sha256(spoken.encode()).hexdigest()!=expected:raise ValueError('reply')
        self.stage='tts';t=time.perf_counter();out=speak(spoken);decode(out);timing('TTS local',t);digest=hashlib.sha256(out).hexdigest()
        self.stage='post_tts_guard'
        if not self.active(b):raise ValueError('revoked')
        t=millis();n=secrets.token_hex(16)
        proof=self.sign(['dotdock/durable/reply/audio/v1',self.origin,b.owner,b.device,b.request,b.scope,b.grant,b.expires,expected,digest,t,n])
        headers={'Content-Type':'audio/wav','Content-Length':str(len(out)),'X-DD-Request':request,'X-DD-Spoken':expected,'X-DD-TS':str(t),'X-DD-Nonce':n,'X-DD-Proof':proof}
        self.stage='audio_upload';started=time.perf_counter()
        with self.http.post('audio',out,headers) as r:
            x=json.loads(r.read(2049))
        timing('HTTP audio complete',started)
        if x!={'ready':True}:raise ValueError('audio failed')
        return x
def read_message(deadline):
    # Two separate newline-terminated messages, each bounded and deadline
    # guarded. Never consume scripts, pipelined commands or arbitrary stdin.
    fd=sys.stdin.fileno();buf=bytearray()
    try:
        while len(buf)<8193:
            remaining=deadline-time.monotonic()
            if remaining<=0 or not select.select([fd],[],[],remaining)[0]:raise ValueError('deadline')
            block=os.read(fd,min(8193-len(buf),8193))
            if not block:raise ValueError('eof')
            buf.extend(block)
            if b'\n' in buf:
                if buf[-1]!=10 or buf.count(b'\n')!=1:raise ValueError('framing')
                value=json.loads(buf)
                if not isinstance(value,dict):raise ValueError('object')
                return value
        raise ValueError('message size')
    finally:buf[:]=b'\0'*len(buf)
def duplex(w,prewake=False):
    # One process, one claim, one answer. It cannot serve a second event or
    # wait indefinitely. The owner-scoped publish must succeed independently
    # before the caller sends the audio line; server audio route validates it.
    started=time.perf_counter()
    w.stage='duplex_input';a=read_message(time.monotonic()+10)
    if set(a)!=set(('box','request_id')):raise ValueError('claim fields')
    claimed,b=w.claim_bound(a['box'],a['request_id'],prewake)
    print(json.dumps(claimed),flush=True);del claimed,a
    # Leave the same exact HTTPS session idle, retaining no raw speech.
    # Never reconnect/retry after an ambiguous POST outcome.
    w.stage='duplex_answer';waited=time.perf_counter()
    remaining=max(0,(b.expires-millis())/1000)
    a=read_message(time.monotonic()+min(110,remaining))
    timing('answer handoff wait',waited)
    # Explicit owner handoff after a verified visual-only publish receipt.
    # No worker network mutation or TTS; the native render ACK completes it.
    if set(a)=={'box','request_id','visual_only'}:
        if a['box']!=b.device or a['request_id']!=b.request or a['visual_only'] is not True or millis()>=b.expires or getattr(w,'spoken_answers',True):raise ValueError('visual-only handoff')
        timing('duplex total',started)
        return {'visual_only':True}
    if set(a)!=set(('box','request_id','spoken','spoken_digest')) or a['box']!=b.device or a['request_id']!=b.request or not hexstr(a['spoken_digest'],64) or not isinstance(a['spoken'],str) or millis()>=b.expires:raise ValueError('exact reply fields')
    x=w.audio(b.device,b.request,a['spoken'],a['spoken_digest'],exact_binding=b)
    timing('duplex total',started)
    return x
def main():
    if len(sys.argv)!=3 or sys.argv[1] not in ('claim','audio','duplex','prewake-duplex'):return 2
    w=None
    try:
        p=Path(sys.argv[2]);st=p.stat()
        if st.st_mode & 0o077 or st.st_size>12000:raise ValueError('permissions')
        w=Worker(json.loads(p.read_text()))
        if sys.argv[1] in ('duplex','prewake-duplex'):x=duplex(w,sys.argv[1]=='prewake-duplex')
        else:
            a=json.loads(sys.stdin.buffer.read(8193))
            x=w.claim(a['box'],a['request_id']) if sys.argv[1]=='claim' else w.audio(a['box'],a['request_id'],a['spoken'],a['spoken_digest'])
        print(json.dumps(x),flush=True);return 0
    except Exception:
        print('DURABLE_VOICE_WORKER_FAILED',file=sys.stderr)
        if os.getenv('DD_TIMING')=='1':print(f'TIMING failure stage={w.stage if w is not None else "init"}',file=sys.stderr,flush=True)
        return 1
    finally:
        if w is not None:w.http.close()
if __name__=='__main__':raise SystemExit(main())
