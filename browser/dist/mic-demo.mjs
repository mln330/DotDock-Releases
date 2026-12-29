export function setupMicDemo({doc=document,win=window,nav=navigator,onPreview}) {
 const start=doc.querySelector('#mic-start'), end=doc.querySelector('#mic-stop'), status=doc.querySelector('#mic-status'), level=doc.querySelector('#mic-level'), speech=doc.querySelector('#mic-speech'), transcript=doc.querySelector('#request-text'), submit=doc.querySelector('#request-preview');
 let generation=0,stream=null,context=null,raf=0,timer=0,rec=null,active=false;
 const clearAudio=()=>{if(raf)win.cancelAnimationFrame(raf);raf=0;if(timer)win.clearTimeout(timer);timer=0;if(stream)for(const track of stream.getTracks())track.stop();stream=null;if(context)Promise.resolve(context.close()).catch(()=>{});context=null;level.value=0};
 function stop(message='Microphone off.') {generation++;clearAudio();if(rec){try{rec.abort()}catch{}rec=null}active=false;start.disabled=false;end.disabled=true;speech.disabled=false;status.textContent=message;}
 function begin(){stop();active=true;start.disabled=true;speech.disabled=true;end.disabled=false;return generation;}
 start.addEventListener('click',async()=>{
  if(!win.isSecureContext||!nav.mediaDevices?.getUserMedia){stop('Microphone unavailable in this browser. Open the Site in Chrome or Safari.');return;}
  const id=begin(); status.textContent='Waiting for microphone permission…';
  try{
   const s=await nav.mediaDevices.getUserMedia({audio:true,video:false});
   if(id!==generation||doc.hidden){for(const t of s.getTracks())t.stop();return;}stream=s;timer=win.setTimeout(()=>{if(id===generation)stop('Microphone test complete. No recording was kept or sent.')},10000);
   const AC=win.AudioContext||win.webkitAudioContext;
   if(!AC){stop('Microphone permission granted, but audio meter is unsupported.');return;}
   context=new AC();const c=context;await c.resume();if(id!==generation)return;if(doc.hidden){stop();return;}
   const source=c.createMediaStreamSource(s),analyser=c.createAnalyser();analyser.fftSize=1024;source.connect(analyser);const buffer=new Uint8Array(analyser.fftSize);
   function paint(){if(id!==generation||!active)return;analyser.getByteTimeDomainData(buffer);let sum=0;for(const v of buffer){const a=(v-128)/128;sum+=a*a}level.value=Math.min(100,Math.round(Math.sqrt(sum/buffer.length)*350));raf=win.requestAnimationFrame(paint)}
   status.textContent='Listening locally for 10 seconds. Speak and watch the meter.';paint();
   for(const track of s.getTracks())track.addEventListener?.('ended',()=>{if(id===generation)stop('Microphone stopped.')},{once:true});
  }catch(e){if(id===generation)stop(e?.name==='NotAllowedError'?'Permission denied or blocked by the app. Try opening the Site in your phone browser.':'Could not start the microphone.')}
 });
 speech.addEventListener('click',async()=>{
   const SR=win.SpeechRecognition||win.webkitSpeechRecognition;
   if(!SR||typeof SR.available!=='function'){stop('On-device transcription is unavailable here. You can still type or test the microphone meter.');return;}
   const id=begin();status.textContent='Checking on-device speech support…';
   try{
     const supported=await SR.available({langs:['en-US'],processLocally:true});
     if(id!==generation||doc.hidden)return;
     if(supported!=='available'){stop('On-device English recognition is not installed or supported. No remote recognition was started. Try typing or use the meter.');return;}
     const r=new SR();if(!('processLocally' in r)){stop('This browser cannot guarantee local speech recognition.');return;}
     rec=r;r.processLocally=true;if(r.processLocally!==true){stop('This browser cannot guarantee local speech recognition.');return;}
     r.lang='en-US';r.continuous=false;r.interimResults=false;
     r.onresult=e=>{if(id!==generation)return;transcript.value=String(e.results?.[0]?.[0]?.transcript??'').slice(0,180);status.textContent='Speech transcribed locally. Review it before previewing.';};
     r.onerror=()=>{if(id===generation)stop('On-device speech recognition did not finish. You can type instead.');};
     r.onend=()=>{if(id===generation){rec=null;stop(transcript.value?'Local transcript ready. Microphone off.':'No speech detected. Microphone off.');}};
     status.textContent='Listening for one phrase, locally only…';r.start();timer=win.setTimeout(()=>{if(id===generation)stop('On-device voice test timed out. Microphone off.')},10000);
   }catch(e){if(id===generation)stop('On-device recognition unavailable on this browser. No remote recognition started.');}
 });
 end.addEventListener('click',()=>stop());
 doc.addEventListener('visibilitychange',()=>{if(doc.hidden)stop('Microphone off: page hidden.');});
 win.addEventListener('pagehide',()=>{stop('Microphone off.');transcript.value='';});
 submit.addEventListener('click',()=>{
   const phrase=transcript.value.trim().toLowerCase();
   if(phrase.includes('weather')&&phrase.includes('exampleville')){onPreview();status.textContent='Showing the captured Exampleville forecast. This is a local response demo, not a live request to Dot.';}
   else status.textContent='This preview understands the Exampleville weather scenario only. Live Dot requests are not connected yet.';
 });
 return {stop};
}
