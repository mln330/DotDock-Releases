"""Run local browser E2E with actual lab+WASM and Worker/SQLite. No real microphone or model.
Chromium fake media device + test SpeechRecognition adapter. Only fixture.invalid is routed;
all other browser network requests are refused. Never run against a deployed Site."""
import json, subprocess, pathlib, time, urllib.request, urllib.error, hashlib, os
from playwright.sync_api import sync_playwright
here=pathlib.Path(__file__).resolve().parent
proc=subprocess.Popen(['node',str(here/'browser-event-e2e-server.mjs')],stdout=subprocess.PIPE,text=True)
try:
    port=json.loads(proc.stdout.readline())['port']; local=f'http://127.0.0.1:{port}'
    def metrics():
        with urllib.request.urlopen(local+'/__fixture/metrics',timeout=4) as r: return json.load(r)
    with sync_playwright() as pw:
        browser=pw.chromium.launch(**({'executable_path':os.environ['DOTDOCK_TEST_CHROMIUM']} if os.environ.get('DOTDOCK_TEST_CHROMIUM') else {}),headless=True,args=['--use-fake-device-for-media-stream','--use-fake-ui-for-media-stream'])
        ctx=browser.new_context(viewport={'width':390,'height':844},device_scale_factor=1,permissions=['microphone'])
        # Test seam at browser ASR output, not native PTT state or UI.
        ctx.add_init_script("""window.fixtureRecognitionCount=0; window.fixturePrompt='';
        class FixtureRecognition {
          constructor(){this.processLocally=false;}
          static async available(){return 'available';}
          start(){window.fixtureRecognitionCount++;this.onstart?.();}
          stop(){this.onresult?.({results:[Object.assign([{transcript:window.fixturePrompt}],{isFinal:true})]});this.onend?.();}
          abort(){}
        };window.SpeechRecognition=FixtureRecognition;window.webkitSpeechRecognition=FixtureRecognition;""")
        def route(r):
            req=r.request
            if not req.url.startswith('https://fixture.invalid/'): r.abort();return
            path=req.url[len('https://fixture.invalid'):]
            data=req.post_data_buffer
            headers={k:v for k,v in req.all_headers().items() if k.lower() not in ['host','connection','content-length','accept-encoding']}
            h=urllib.request.Request(local+path,data=data,headers=headers,method=req.method)
            try: response=urllib.request.urlopen(h,timeout=10)
            except urllib.error.HTTPError as e: response=e
            with response:
                r.fulfill(status=response.status,headers=dict(response.headers),body=response.read())
        ctx.route('**/*',route)
        page=ctx.new_page()
        errs=[]
        page.on('pageerror',lambda e:errs.append(str(e)))
        for i,prompt in enumerate(['Compare fictional telescope observation counts on a graph','Summarize two fictional print queue sizes as cards'],1):
            page.goto('https://fixture.invalid/')
            page.wait_for_function("document.querySelector('#connection-heading').textContent.includes('Connected')",timeout=15000)
            page.evaluate("(p)=>window.fixturePrompt=p",prompt)
            page.locator('#connection-consent').click()
            screen=page.locator('#screen');screen.scroll_into_view_if_needed()
            box=screen.bounding_box(); assert box
            def tap(x,y): page.mouse.click(box['x']+box['width']*x/320,box['y']+box['height']*y/480)
            tap(160,390)
            page.wait_for_function('window.fixtureRecognitionCount===1',timeout=12000)
            assert len(metrics()['rows'])==i-1,'sent before Stop'
            listening=hashlib.sha256(screen.screenshot()).hexdigest()
            tap(160,390)
            until=time.monotonic()+15
            while time.monotonic()<until:
                page.wait_for_timeout(100)
                m=metrics()
                if len(m['rows'])==i and m['rows'][-1]['state']=='acknowledged':break
            else: raise AssertionError(str(metrics()))
            assert not m['errors'],m
            assert len(m['delivered'])==i and len(m['claims'])==i
            assert m['claims'][-1]['text']==prompt
            assert m['rows'][-1]['transcript'] is None and m['rows'][-1]['view'] is None
            assert m['rows'][-1]['request_id']==m['claims'][-1]['id']==m['delivered'][-1]['id']
            assert hashlib.sha256(screen.screenshot()).hexdigest()!=listening
            timing=m['metrics'][-1]
            assert 'ack' in timing,timing
            print(f'PASS browser PTT {i}: exact callback ID, one claim and native rendered ACK in {timing["ack"]-timing["submitted"]} ms (synthetic callback/model)')
        assert not errs,errs
        browser.close()
finally:
    proc.terminate()
    try:proc.wait(timeout=5)
    except subprocess.TimeoutExpired: proc.kill()
