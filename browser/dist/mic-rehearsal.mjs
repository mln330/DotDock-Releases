import createRenderer from "./dotdock-renderer-v8.mjs";
import {installLocalPTT} from "./local-weather-ptt.mjs";
const canvas=document.getElementById("screen"),ask=document.getElementById("ask"),status=document.getElementById("status");
let closed=false,module,ptt,timer,counter=0;
const snapshot={version:2,view_id:"rehearsal-exampleville-20261222",title:"Weather rehearsal",nodes:[{type:"hero",icon:"partly",label:"Mostly sunny",value:"36°F",detail:"Dec 22, 2026 / 3:28 PM PT"},{type:"rows",children:[{type:"row",icon:"rain",label:"Tue 22 Shwr",primary:"H 38°",secondary:"L 34°"},{type:"row",icon:"rain",label:"Wed 23 Rain",primary:"H 45°",secondary:"L 42°"},{type:"row",icon:"rain",label:"Thu 24 Shwrs",primary:"H 46°",secondary:"L 39°"},{type:"row",icon:"rain",label:"Fri 25 Rain",primary:"H 48°",secondary:"L 35°"},{type:"row",icon:"rain",label:"Sat 26 Shwrs",primary:"H 49°",secondary:"L 42°"}]}]};
const call=(name,types=[],args=[])=>module.ccall(name,"number",types,args);
function render(spec){const raw=JSON.stringify(spec);if(call("dd_render_view",["string"],[raw])!==1)throw Error("renderer rejected");call("dd_render_tick",["number"],[100]);}
function close(message){closed=true;ptt?.close();clearInterval(timer);if(message)status.textContent=message;module=null;ask.disabled=true;canvas.getContext("2d").clearRect(0,0,320,480);canvas.hidden=true;}
try{
 ptt=installLocalPTT({enable:document.getElementById("enable-mic"),assist:document.getElementById("assist-mic"),hold:document.getElementById("hold-mic"),review:document.getElementById("review"),cancel:document.getElementById("cancel-voice"),submit:ask,feedback:document.getElementById("voice-status"),isLive:()=>!closed&&!!module});
 module=await createRenderer({canvas,locateFile:(path,prefix)=>prefix+(path==="dotdock-renderer.wasm"?"dotdock-renderer-v8.wasm":path)});
 call("dd_render_init");
 render({version:1,view_id:"rehearsal-ready",title:"DotDock rehearsal",nodes:[{type:"heading",text:"LOCAL PREVIEW"},{type:"text",text:"Speak or type Exampleville weather, review, then display a historical forecast. Nothing is sent to your Dot."}]});
 status.textContent="Ready for local rehearsal. No live Dot connection.";ptt.setAvailable(true);
 timer=setInterval(()=>{if(!closed)call("dd_render_tick",["number"],[100])},100);
 ask.onclick=()=>{if(closed||ask.disabled||!ptt.canSubmit()||!ptt.consume())return;try{counter++;render({...snapshot,view_id:"rehearsal-exampleville-"+counter});status.textContent="Historical local snapshot displayed. Not live weather; no request was sent to NOVA. Try the mic again.";}catch{status.textContent="Native renderer rejected the local snapshot."}finally{ptt.setAvailable(true)}};
 globalThis.addEventListener?.("pagehide",()=>close("Rehearsal closed."));
}catch{close("Native renderer could not start.");}
