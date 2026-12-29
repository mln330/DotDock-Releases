// Portable native DOM harness alternative to Chromium. Same exact browser JS, WASM and local test server.
import fs from 'node:fs';import assert from 'node:assert/strict';import {createHash} from 'node:crypto';
import {pathToFileURL,fileURLToPath} from 'node:url';import path from 'node:path';import {spawn} from 'node:child_process';import {once} from 'node:events';
const here=path.dirname(fileURLToPath(import.meta.url)),dir=path.resolve(here,'../../browser/dist');
const child=spawn(process.execPath,[path.join(here,'browser-event-e2e-server.mjs')],{stdio:['ignore','pipe','inherit']});
try{
 const [data]=await once(child.stdout,'data');const base='http://127.0.0.1:'+JSON.parse(String(data)).port;
 const realFetch=globalThis.fetch;
 const metrics=async()=>await(await realFetch(base+'/__fixture/metrics')).json();
 const top=await realFetch(base+'/',{headers:{'sec-fetch-site':'none','sec-fetch-mode':'navigate','sec-fetch-dest':'document'}});
 assert.equal(top.status,200);const html=await top.text();const end=Number(html.match(/data-live-end="(\d+)"/)[1]);assert.ok(end>Date.now());
 const nodes=new Map();let frame,interval,permissions=0,recognition,transcript;
 globalThis.ImageData=class{constructor(data){this.data=data}};
 const node=()=>({dataset:{liveEnd:String(end)},value:'',textContent:'',disabled:false,hidden:false,addEventListener(){},scrollIntoView(){},classList:{toggle(){},contains(){return false}},getContext(){return{putImageData(im){frame=Buffer.from(im.data)}}},getBoundingClientRect(){return{left:0,top:0,width:320,height:480}},setPointerCapture(){throw Error('simulated unavailable capture')}});
 globalThis.document={hidden:false,querySelector(id){if(!nodes.has(id))nodes.set(id,node());return nodes.get(id)},addEventListener(){},removeEventListener(){}};
 class Recognition{static async available(){return 'available'}constructor(){this.processLocally=false;recognition=this}start(){this.onstart?.()}stop(){this.onresult?.({results:[Object.assign([{transcript}],{isFinal:true})]});this.onend?.()}abort(){}}
 const rawTimeout=setTimeout,delay=ms=>new Promise(r=>rawTimeout(r,ms));
 globalThis.window={isSecureContext:true,SpeechRecognition:Recognition,addEventListener(){},removeEventListener(){},clearTimeout,setTimeout:(fn,ms)=>{let h=rawTimeout(fn,ms);if(ms>30000)h.unref();return h},confirm(){return false}};globalThis.setTimeout=window.setTimeout;
 Object.defineProperty(globalThis,'navigator',{value:{mediaDevices:{async getUserMedia(){permissions++;return{getTracks:()=>[{stop(){}}]}}},configurable:true}});
 globalThis.location={search:''};globalThis.setInterval=fn=>{interval=fn;return 1};
 globalThis.fetch=async(route,opts={})=>{assert.ok(typeof route==='string'&&route.startsWith('/api/'));return realFetch(base+route,{...opts,headers:{...opts.headers,'origin':'https://fixture.invalid','sec-fetch-site':'same-origin'}})};
 let src=fs.readFileSync(path.resolve(here,'../../browser/unified-lab/lab-main.mjs'),'utf8');
 for(const m of ['native-ptt-main.mjs','dotdock-renderer-v23.mjs'])src=src.replace(`import('/${m}')`,`import('${pathToFileURL(path.join(dir,m)).href}')`);
 src=src.replace("import('/lab-transport.mjs')",`import('${pathToFileURL(path.resolve(here,'../../browser/unified-lab/live-transport.mjs')).href}')`)
 .replace("import('/status-delivery.mjs')",`import('${pathToFileURL(path.resolve(here,'../../browser/unified-lab/status-delivery.mjs')).href}')`);
 await new(Object.getPrototypeOf(async function(){}).constructor)(src)();
 const $=id=>document.querySelector('#'+id),screen=$('screen');
 assert.equal($('connection-heading').textContent,'Connected · live Dot test');$('connection-consent').onclick();
 const tap=(x,y)=>{const e={pointerId:1,clientX:x,clientY:y,preventDefault(){},pointerType:'touch',target:screen};screen.onpointerdown(e);screen.onpointerup(e);interval()};
 const sha=()=>createHash('sha256').update(frame).digest('hex');
 transcript='Graph fictional greenhouse humidity readings, please.';tap(160,390);await delay(60);interval();assert.equal(permissions,1);assert.ok(recognition);assert.equal((await metrics()).rows.length,0);const listening=sha();
 tap(160,390);
 for(let i=0;i<40;i++){await delay(100);interval();if((await metrics()).rows[0]?.state==='acknowledged')break;}
 const m=await metrics();assert.deepEqual(m.errors,[]);assert.equal(m.rows.length,1);assert.equal(m.rows[0].state,'acknowledged');assert.equal(m.rows[0].transcript,null);assert.equal(m.rows[0].view,null);assert.equal(m.claims[0].text,transcript);assert.equal(m.delivered[0].id,m.claims[0].id);assert.notEqual(sha(),listening);
 console.log('PASS exact normal native Ask/Stop -> actual HTTP Worker/SQLite -> signed synthetic callback -> one exact claim -> native chart -> ACK',m.metrics[0].ack-m.metrics[0].submitted,'ms (not model/physical timing)');
} finally {child.kill('SIGTERM');}
