import fs from 'node:fs';import assert from 'node:assert/strict';import crypto from 'node:crypto';import {setupNativePtt} from './native-ptt.mjs';import create from './dist/dotdock-renderer.mjs';
globalThis.ImageData=class{constructor(data){this.data=data}};let egress=0;globalThis.fetch=async()=>{egress++;throw Error('no network')};
const flush=async()=>{for(let i=0;i<12;i++)await Promise.resolve()};
function deferred(){let resolve,reject;const p=new Promise((a,b)=>{resolve=a;reject=b});return{p,resolve,reject}};
async function harness({denied=false,unsupported=false,provider=false,delayedStart=false,transport,scopeExpiresMs=Date.now()+120000}={}){let frame,permissionCalls=0,tracksStopped=0,recognitions=[],requests=[],signals=[],timers=new Map(),allTimers=new Map(),tid=0,extraEvents=[];const permit=deferred(),pendingReply=deferred();const mediaDevices={getUserMedia(){permissionCalls++;return permit.p}};const doc={hidden:false,events:{},addEventListener(k,f){this.events[k]=f},removeEventListener(){}};class Recognition{static async available(){return unsupported?'unavailable':'available'}constructor(){this.processLocally=false;recognitions.push(this)}start(){assert.equal(this.processLocally,!unsupported);if(!delayedStart)this.onstart?.()}stop(){this.stopCalled=true}abort(){this.aborted=true;this.abortCount=(this.abortCount||0)+1;this.onend?.()}speech(text){this.onresult?.({results:[Object.assign([{transcript:text}],{isFinal:true})]})}end(){this.onend?.()}}const win={isSecureContext:true,SpeechRecognition:Recognition,setTimeout(fn){let id=++tid;timers.set(id,fn);allTimers.set(id,fn);return id},clearTimeout(id){timers.delete(id)},events:{},addEventListener(k,f){this.events[k]=f},removeEventListener(k){delete this.events[k]}};const native=await create({canvas:{getContext:()=>({putImageData(im){frame=Buffer.from(im.data)}})}});const call=(name,types=[],args=[])=>name==="dd_render_ptt_event"&&extraEvents.length?extraEvents.shift():native.ccall(name,'number',types,args);call('dd_render_init');const ptt=setupNativePtt({call,win,doc,mode:"owner-live",scopeExpiresMs,allowProviderRecognition:async()=>provider,nav:{mediaDevices},submitTranscript:async (text,ctx)=>{requests.push(text);signals.push(ctx.signal);assert.equal(ctx.source,"native_voice");return transport(text,ctx)}});const tick=(ms=300)=>{call('dd_render_tick',['number'],[ms]);ptt.drain()};const touch=(x,y,p)=>{call('dd_render_touch',['number','number','number'],[x,y,p]);ptt.drain()};const tap=(x=160,y=390)=>{touch(x,y,1);tick(100);touch(x,y,0);tick(500)};const shot=name=>{assert.equal(frame.length,320*480*4);fs.writeFileSync(name+'.rgba',frame);return crypto.createHash('sha256').update(frame).digest('hex')};return{frame:()=>Buffer.from(frame),call,tick,touch,tap,shot,permit,pendingReply,recognitions,requests,signals,timers,allTimers,doc,win,extraEvents,permissionCalls:()=>permissionCalls,tracksStopped:()=>tracksStopped,grant(){permit.resolve({getTracks:()=>[{stop(){tracksStopped++}}]})},deny(){permit.reject(Object.assign(Error('permission'),{name:'NotAllowedError'}))},ptt};}


const source=fs.readFileSync(process.env.DOTDOCK_LIVE_UI_FIXTURE || 'generic-live-ui-v4.mjs','utf8');
const pointerSource=source.substring(source.indexOf(' function touch(e,p)'),source.indexOf(' }catch{if(!expired)'));
assert.match(pointerSource,/screen.onpointerdown/);
function scaledHarness(h,width,height,left,top){
 const screen={setPointerCapture(id){assert.equal(id,7)},getBoundingClientRect(){return {left,top,width,height,right:left+width,bottom:top+height}}};
 new Function('screen','ptt','expired','end','call','let pointer=null; const window={addEventListener(){}};'+pointerSource)(screen,h.ptt,false,Date.now()+120000,h.call);
 const press=(x,y)=>{const e={pointerId:7,clientX:left+(x+.5)*width/320,clientY:top+(y+.5)*height/480,buttons:1};screen.onpointerdown(e);screen.onpointerup({...e,buttons:0});};
 return{screen,press};
}
const digest=(h)=>crypto.createHash('sha256').update(h.frame().subarray(320*158*4,320*424*4)).digest('hex');
for(const [w,hh,left,top] of [[258,387,43,291],[320,480,20,170]]){
 let context,completion=deferred();let h=await harness({transport:(_text,ctx)=>{context=ctx;return completion.p}});
 let {press,screen}=scaledHarness(h,w,hh,left,top);
 let home=digest(h);
 press(125,450);let apps=digest(h);assert.notEqual(apps,home);
 press(150,204);let cost=digest(h);assert.notEqual(cost,apps);
 press(230,350);let plus=digest(h);assert.notEqual(plus,cost);
 press(80,350);assert.equal(digest(h),cost);
 press(125,450);assert.equal(digest(h),apps);
 press(150,280);let timer=digest(h);assert.notEqual(timer,apps);
 press(160,350);let stopped=digest(h);assert.notEqual(stopped,timer);
 press(160,350);assert.equal(digest(h),timer);
 press(200,450);let inbox=digest(h);assert.notEqual(inbox,timer);
 press(275,450);let setup=digest(h);assert.notEqual(setup,inbox);
 press(150,350);let details=digest(h);assert.notEqual(details,setup);
 press(45,450);assert.equal(digest(h),home);
 // Actual scaled wrapper quick press/release (no synthetic delay) initiates mic.
 press(160,390);assert.equal(h.permissionCalls(),1);h.grant();await flush();h.tick();
 assert.equal(h.recognitions.length,1);h.recognitions[0].speech('Show a test view');
 press(160,390);assert.equal(h.recognitions[0].stopCalled,true);h.recognitions[0].end();await flush();h.tick();
 assert.deepEqual(h.requests,['Show a test view']);
 press(160,390);assert.equal(context.signal.aborted,true);assert.equal(digest(h),home);
 // Navigation while capture is active cancels and routes to Apps.
 press(160,390);await flush();h.tick();let active=h.recognitions[1];press(125,450);assert.equal(active.abortCount,1);assert.equal(digest(h),apps);
 press(45,450);assert.equal(digest(h),home);
 h.ptt.dispose();
}
assert.equal(egress,0);console.log('PASS exact live wrapper scaled/offset pointer handler quick press/release through real native WASM: Home/Apps/Inbox/Setup/details, local cost +/- and timer stop/start, native Ask/Stop/transmit/Cancel, nav cancels capture; 258x387 mobile and 320x480 no egress');
