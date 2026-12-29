// Local-first PTT. Browser-assisted mode is separately explicit opt-in; the app never uploads audio or transcript.
const PHRASES=new Set(["exampleville weather","exampleville forecast","weather in exampleville","weather forecast for exampleville","what is the weather in exampleville","what's the weather in exampleville","what is the weather forecast in exampleville","what's the weather forecast in exampleville","what is the weather forecast for exampleville","what's the weather forecast for exampleville","what is the forecast for exampleville","what's the forecast for exampleville","show me the exampleville weather forecast","what is the weather like in exampleville","what's the weather like in exampleville"]);
export function matchesWeather(text){return typeof text==="string"&&text.length<=120&&PHRASES.has(text.trim().toLowerCase().replace(/[’]/g,"'").replace(/[.?!]+$/,"").replace(/ +/g," "))}
export function installLocalPTT({enable,assist,hold,review,cancel,submit,feedback,isLive,recognitionClass=globalThis.SpeechRecognition??globalThis.webkitSpeechRecognition,doc=globalThis.document,win=globalThis,clock=Date.now}){
 let live=false,mode="none",localUnavailable=false,closed=false,held=false,rec=null,serial=0,started=false,released=false,ended=false,transcript="",confirmTimer=null,recordTimer=null,checkId=0;
 const say=x=>feedback.textContent=x;
 const valid=()=>!closed&&live&&!doc.hidden&&isLive();
 const sync=()=>{enable.disabled=!valid()||mode!=="none";assist.hidden=!localUnavailable||mode!=="none";assist.disabled=!valid()||!localUnavailable||mode!=="none"||typeof recognitionClass!=="function";hold.disabled=!valid()||mode==="none"||!!rec&&!held;review.disabled=!valid()||!!rec;cancel.disabled=!valid()||!rec&&!review.value;submit.disabled=!valid()||!!rec||!matchesWeather(review.value)};
 const reset=()=>{serial++;checkId++;held=false;started=false;released=false;ended=false;transcript="";if(recordTimer!==null)clearTimeout(recordTimer);if(confirmTimer!==null)clearTimeout(confirmTimer);recordTimer=confirmTimer=null;let old=rec;rec=null;if(old)try{old.abort()}catch{}review.value="";hold.setAttribute("aria-pressed","false");sync()};
 function abort(message){reset();if(valid())say(message)}
 async function activate(){
  if(!valid()||mode!=="none")return;
  const attempt=++checkId;enable.disabled=true;say("Checking installed local speech support...");
  try{
   const C=recognitionClass;if(typeof C!=="function"||typeof C.available!=="function")throw Error();
   const probe=new C();if(!("processLocally" in probe))throw Error();
   probe.processLocally=true;if(probe.processLocally!==true)throw Error();
   const result=await C.available({langs:["en-US"],processLocally:true});
   if(attempt!==checkId||!valid())return;
   if(result!=="available"){localUnavailable=true;say("Local recognition is not installed or supported. Type the request, or explicitly choose browser-assisted speech.");return;}
   mode="local";say("Local speech is ready. Hold the microphone button, speak, release, then review and send.");
  }catch{if(attempt===checkId&&valid()){localUnavailable=true;say("Local speech recognition is unavailable. Type the request, or explicitly choose browser-assisted speech.");}}
  finally{sync()}
 }
 function begin(e){
  if(!valid()||mode==="none"||rec||held)return;
  if(e?.type==="pointerdown"&&e.button!==undefined&&e.button!==0)return;
  if(e?.type==="keydown"&&(![" ","Enter"].includes(e.key)||e.repeat))return;
  e?.preventDefault?.();review.value="";transcript="";held=true;started=false;released=false;ended=false;const id=++serial;
  const C=recognitionClass;try{rec=new C();if(mode==="local"){if(!("processLocally" in rec))throw Error();rec.processLocally=true;if(rec.processLocally!==true)throw Error();}else if(mode==="browser"&&"processLocally" in rec)rec.processLocally=false;
   rec.lang="en-US";rec.continuous=true;rec.interimResults=false;rec.maxAlternatives=1;const instance=rec;
   hold.setAttribute("aria-pressed","true");say("Hold while the microphone activates…");sync();
   if(e?.type==="pointerdown"&&e.pointerId!==undefined)try{hold.setPointerCapture?.(e.pointerId)}catch{}
   instance.onstart=()=>{if(serial!==id||rec!==instance||!valid()){try{instance.abort()}catch{}return;}if(!held){abort("Recording cancelled before activation. Hold again.");return;}started=true;say(mode==="local"?"Listening locally. Release to finish.":"Browser-assisted listening (audio may be processed by its provider). Release to finish.");};
   instance.onresult=e=>{if(serial!==id||rec!==instance||!valid()||!started)return;let text="";for(let i=0;i<e.results.length;i++){const r=e.results[i];if(r.isFinal&&typeof r[0]?.transcript==="string"){text+=(text?" ":"")+r[0].transcript;if(text.length>120){abort("Transcript too long. Type Exampleville weather.");return;}}}transcript=text;};
   instance.onerror=()=>{if(serial===id&&rec===instance)abort("Microphone denied or local speech unavailable. Type the request or retry.");};
   instance.onend=()=>{if(serial!==id||rec!==instance||!valid())return;if(!started){abort("No complete press-to-talk. Hold and release again.");return;}ended=true;if(held&&transcript){say("Recognition finished. Release to review.");return;}if(!released){abort("No complete press-to-talk. Hold and release again.");return;}finish();};
   recordTimer=setTimeout(()=>{if(serial===id)abort("Recording time limit reached. No request sent.");},8000);
   rec.start();
  }catch{abort("Local speech could not start. Type the request instead.")}
 }
 function finish(){if(recordTimer!==null)clearTimeout(recordTimer);if(confirmTimer!==null)clearTimeout(confirmTimer);rec=null;held=false;started=false;released=false;ended=false;hold.setAttribute("aria-pressed","false");review.value=transcript.slice(0,120);transcript="";sync();say(matchesWeather(review.value)?"Review the transcript, then tap Send reviewed request.":"Not an accepted Exampleville weather phrase. Edit the text or try again.");}
 function release(e){
  if(e?.type==="keyup"&&![" ","Enter"].includes(e.key))return;if(!held||!rec)return;
  e?.preventDefault?.();held=false;hold.setAttribute("aria-pressed","false");if(!started){abort("Recording cancelled before activation. Hold again.");return;}released=true;say("Finishing speech…");if(ended){finish();return;}
  try{const instance=rec,id=serial;instance.stop();if(rec===instance&&serial===id)confirmTimer=setTimeout(()=>{if(rec===instance&&serial===id)abort("Local speech did not complete. No request sent.")},2500);}catch{abort("No transcript. Try again or type.");}sync();
 }
 enable.addEventListener("click",activate);
 assist.addEventListener("click",()=>{if(!valid()||!localUnavailable||mode!=="none"||typeof recognitionClass!=="function")return;mode="browser";say("Browser-assisted speech enabled by you. Audio may be processed by your browser provider. Hold, speak only the public test phrase, release and review.");sync()});
 hold.addEventListener("pointerdown",begin);hold.addEventListener("pointerup",release);hold.addEventListener("pointercancel",()=>{if(held||rec)abort("Recording cancelled. No request sent.")});hold.addEventListener("lostpointercapture",()=>{if(held)abort("Recording cancelled. No request sent.")});
 hold.addEventListener("keydown",begin);hold.addEventListener("keyup",release);hold.addEventListener("contextmenu",e=>e.preventDefault());
 win.addEventListener?.("blur",()=>{if(rec||held)abort("Recording cancelled. No request sent.")});
 win.addEventListener?.("pagehide",()=>{closed=true;live=false;reset()});
 doc.addEventListener?.("visibilitychange",()=>{if(doc.hidden){abort("Recording cancelled. No request sent.");}});
 review.addEventListener("input",()=>{if(review.value.length>120)review.value=review.value.slice(0,120);sync();if(valid())say(matchesWeather(review.value)?"Review the transcript, then tap Send reviewed request.":"Type or say a supported Exampleville weather phrase.");});
 cancel.addEventListener("click",()=>abort("Cancelled. No request sent."));
 sync();
 return {setAvailable(x){live=!!x;if(!live){mode="none";localUnavailable=false;reset();say("Voice and typing are disabled while the private request is pending or disconnected.");}sync();},canSubmit(){return valid()&&!rec&&matchesWeather(review.value)},consume(){if(!this.canSubmit())return false;reset();return true;},close(){closed=true;live=false;mode="none";reset();say("Private session closed. Microphone disabled.");}};
}
