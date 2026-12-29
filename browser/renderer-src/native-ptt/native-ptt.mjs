// Native event-driven phone microphone adapter. Transport is injected explicitly.
// Provider recognition only with explicit separate consent.
export function setupNativePtt({call,win=window,nav=navigator,doc=document,submitTranscript,mode="rehearsal",scopeExpiresMs,allowProviderRecognition=async()=>false}) {
  if(!['rehearsal','owner-live'].includes(mode))throw TypeError('Invalid voice mode');
  const live=mode==='owner-live';
  if(live&&!Number.isSafeInteger(scopeExpiresMs))throw TypeError('Owner-live scope expiry required');
  if(typeof submitTranscript!=='function')throw TypeError('Explicit transcript transport required');
  let active=null,permissionEstablished=false,providerConsent=null,disposed=false,viewTimer=null,viewEpoch=0;
  const now=()=>Date.now();
  function clearView(){if(!live)return;viewEpoch++;if(viewTimer!==null)win.clearTimeout(viewTimer);viewTimer=null;call('dd_render_ptt_clear_view');}
  const gen=()=>call('dd_render_ptt_generation');
  const owned=a=>!!a&&active===a&&!disposed;
  const current=a=>owned(a)&&!doc.hidden&&(!live||now()<scopeExpiresMs);
  const signal=(a,code,text='')=>{if(!a||active!==a||disposed)return false;return call('dd_render_ptt_update',['number','number','string'],[a.generation,code,text])===1};
  function stopTracks(a){if(a?.stream){for(const t of a.stream.getTracks())try{t.stop()}catch{}a.stream=null;}}
  function abortRecognition(r){try{r?.abort()}catch{}}
  function disarm(a){a.timerVersion++;if(a.timer!==null)win.clearTimeout(a.timer);a.timer=null;}
  function arm(a,ms){disarm(a);const epoch=a.timerVersion;const remaining=live?Math.min(ms,scopeExpiresMs-now()):ms;a.timer=win.setTimeout(()=>{if(owned(a)&&a.timerVersion===epoch)error(a,14);},Math.max(0,remaining));}
  function clear(a){if(!a)return;disarm(a);stopTracks(a);const r=a.rec;a.rec=null;abortRecognition(r);a.controller.abort();}
  function cancel(){const a=active;active=null;clear(a);}
  function error(a,code){if(active!==a)return;signal(a,code);clearView();cancel();}
  const badText=x=>/[\p{Cc}\p{Cf}\p{Cs}]/u.test(x);
  const bytes=x=>new TextEncoder().encode(x).length;
  function bounded(a){const raw=a.transcript;if(badText(raw)){error(a,15);return null;}if(raw.length>500||bytes(raw)>500){error(a,16);return null;}const text=raw.trim();if(!text){error(a,12);return null;}return text;}
  function finished(a){if(!current(a)||a.submitted)return;const text=bounded(a);if(!text)return;a.finished=true;disarm(a);stopTracks(a);if(a.stopped){a.submitted=true;if(!signal(a,2,text)){error(a,15);return;}drain();}else {if(!signal(a,5,text)){error(a,15);return;}arm(a,30000);}}
  async function start(generation){
    cancel();clearView();const a={generation,stream:null,rec:null,transcript:'',stopped:false,finished:false,timer:null,timerVersion:0,controller:new AbortController()};active=a;
    if(!current(a)){error(a,live&&now()>=scopeExpiresMs?14:13);return;}
    if(!win.isSecureContext||!nav.mediaDevices?.getUserMedia){error(a,11);return;}
    arm(a,30000); // includes permission/browser service negotiation and absent onstart
    try{
      if(!permissionEstablished){const s=await nav.mediaDevices.getUserMedia({audio:true,video:false});if(!current(a)){for(const t of s.getTracks())try{t.stop()}catch{}return;}a.stream=s;permissionEstablished=true;stopTracks(a);}
      const SR=win.SpeechRecognition||win.webkitSpeechRecognition;
      if(!SR){error(a,11);return;}
      const r=new SR();let local=false;
      if('processLocally' in r&&typeof SR.available==='function'){
        try{local=(await SR.available({langs:['en-US'],processLocally:true}))==='available';}catch{}
      }
      if(!current(a))return;
      if(local){r.processLocally=true;if(r.processLocally!==true){error(a,11);return;}}
      else{
        if(providerConsent===null){const decision=(await allowProviderRecognition())===true;if(!current(a))return;providerConsent=decision;}
        if(!current(a))return;
        if(providerConsent!==true){error(a,11);return;}
        if('processLocally' in r)r.processLocally=false;
      }
      a.rec=r;r.lang='en-US';r.continuous=false;r.interimResults=false;
      const owns=()=>current(a)&&a.rec===r;
      r.onstart=()=>{
        // Pending browser recognition permission may resolve even after abort().
        // Re-abort precisely this stale instance, never whatever newer session owns.
        if(!owns()||a.stopped){abortRecognition(r);return;}
        if(a.started)return;a.started=true;if(!signal(a,1)){error(a,15);return;}arm(a,30000);
      };
      r.onresult=e=>{
        if(!owns()||!a.started)return;
        const results=e.results;const count=results?.length||0;
        if(!Number.isSafeInteger(count)||count<0||count>500){error(a,16);return;}
        let text='',total=0;
        for(let i=0;i<count;i++){
          const result=results[i];if(!result||result.isFinal===false)continue;
          const chunk=result[0]?.transcript;
          if(typeof chunk!=='string'){error(a,15);return;}
          // A length check precedes encoding: never allocate an unbounded UTF-8 buffer.
          if(chunk.length>500){error(a,16);return;}
          if(badText(chunk)){error(a,15);return;}
          const n=bytes(chunk)+(text?1:0);
          if(total+n>500){error(a,16);return;}
          total+=n;text+=(text?' ':'')+chunk;
        }
        a.transcript=text;
      };
      r.onerror=e=>{if(!owns())return;if(e?.error==='not-allowed'||e?.error==='service-not-allowed')permissionEstablished=false;error(a,e?.error==='not-allowed'||e?.error==='service-not-allowed'?10:e?.error==='no-speech'?12:13);};
      r.onend=()=>{if(!owns())return;if(!a.started){error(a,13);return;}a.rec=null;finished(a);};
      if(!current(a)){abortRecognition(r);return;}
      r.start();
    }catch(e){if(current(a)){if(e?.name==='NotAllowedError'||e?.name==='SecurityError'){permissionEstablished=false;error(a,10);}else error(a,13);}}
  }
  function stop(generation){const a=active;if(!current(a)||a.generation!==generation)return;a.stopped=true;if(a.finished){finished(a);return;}arm(a,5000);try{if(a.rec)a.rec.stop();else error(a,13);}catch{error(a,13);}}
  async function submit(generation){
    const a=active;if(!current(a)||a.generation!==generation||!a.started||!a.stopped||!a.submitted||a.transportStarted)return;
    a.transportStarted=true;const text=bounded(a);if(!text)return;const deadlineMs=Math.min(now()+120000,live?scopeExpiresMs:Number.MAX_SAFE_INTEGER);arm(a,deadlineMs-now());
    let rendered=false;
    const renderView=(raw,expiresMs)=>{
      if(!live||rendered||!current(a)||gen()!==generation||typeof raw!=='string'||!Number.isSafeInteger(expiresMs))return false;
      const ttl=Math.min(180000,expiresMs-now(),scopeExpiresMs-now());
      if(ttl<=0||!Number.isSafeInteger(ttl))return false;
      if(call('dd_render_ptt_view',['number','string','number'],[generation,raw,ttl])!==1)return false;
      rendered=true;const epoch=++viewEpoch;viewTimer=win.setTimeout(()=>{if(viewEpoch!==epoch)return;clearView();if(current(a))error(a,14);},ttl);
      return true;
    };
    try{
      const ok=await submitTranscript(text,{signal:a.controller.signal,generation:a.generation,source:'native_voice',renderView,deadlineMs});
      if(!current(a))return;
      if(ok===true&&(!live||rendered)){
        if(!signal(a,live?6:3)){error(a,15);return;}cancel();
      }else error(a,15);
    }catch{if(current(a))error(a,15);}
  }
  function drain(){if(disposed)return;for(let i=0;i<8;i++){const event=call('dd_render_ptt_event');if(!event)break;const g=gen();if(event===1)void start(g);else if(event===2)stop(g);else if(event===3)void submit(g);else if(event===4){clearView();cancel();}}}
  const interrupt=()=>{if(active)error(active,13);else clearView();};
  const onHidden=()=>{if(doc.hidden)interrupt();};
  const onPageHide=()=>{interrupt();disposed=true;};
  doc.addEventListener?.('visibilitychange',onHidden);win.addEventListener?.('pagehide',onPageHide);win.addEventListener?.('blur',interrupt);win.addEventListener?.('orientationchange',interrupt);
  call('dd_render_ptt_mode',['number'],[live?2:1]);
  return {drain,interrupt,dispose(){cancel();clearView();disposed=true;call('dd_render_ptt_enable',['number'],[0]);doc.removeEventListener?.('visibilitychange',onHidden);win.removeEventListener?.('pagehide',onPageHide);win.removeEventListener?.('blur',interrupt);win.removeEventListener?.('orientationchange',interrupt);}};
}
