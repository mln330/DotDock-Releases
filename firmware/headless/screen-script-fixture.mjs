// Executes the exact firmware screen.html script with a minimal deterministic
// browser adapter. Actual compiled native LVGL WASM implements view/touch/frame.
// No model, hardware, microphone or physical browser; no network egress.
import fs from 'node:fs';
import vm from 'node:vm';
import crypto from 'node:crypto';
import assert from 'node:assert/strict';
import load from '../../browser/dist/dotdock-renderer-v23.mjs';
const html=fs.readFileSync(new URL('./main/screen.html',import.meta.url),'utf8');
const source=html.match(/<script>\s*([\s\S]*?)<\/script>/)[1].replace('__TOKEN__','a'.repeat(32));
const sample=html.match(/<textarea[^>]*>([\s\S]*?)<\/textarea>/)[1];
const wasm=new WebAssembly.Module(fs.readFileSync(new URL('../../browser/dist/dotdock-renderer-v23.wasm',import.meta.url)));
const digest=b=>crypto.createHash('sha256').update(b).digest('hex');
globalThis.ImageData=class{constructor(data){this.data=data}};
let rgba;
const native=await load({canvas:{getContext(){return{putImageData(frame){rgba=Buffer.from(frame.data)}}}},instantiateWasm(imports,receive){const instance=new WebAssembly.Instance(wasm,imports);receive(instance,wasm);return instance.exports}});
const c=(name,t=[],a=[])=>native.ccall(name,'number',t,a);
c('dd_render_init');c('dd_render_ptt_enable',['number'],[0]);
const tick=(ms=100)=>c('dd_render_tick',['number'],[ms]);
function packet(){
 tick();const parts=[],expected=new Uint8ClampedArray(320*480*4);
 for(let y=0;y<480;y+=12){const h=Math.min(12,480-y),tile=Buffer.alloc(8+320*h*2);
  [0,y,320,h].forEach((v,i)=>tile.writeUInt16LE(v,i*2));
  for(let i=0;i<320*h;i++){const v=(y*320+i)*4,r=Math.round(rgba[v]*31/255),g=Math.round(rgba[v+1]*63/255),b=Math.round(rgba[v+2]*31/255);
   tile.writeUInt16LE((r<<11)|(g<<5)|b,8+i*2);
   expected[v]=r*255/31;expected[v+1]=g*255/63;expected[v+2]=b*255/31;expected[v+3]=255;
  }parts.push(tile);
 }return{bytes:Buffer.concat(parts),expected:Buffer.from(expected)};
}
const flush=async()=>{for(let i=0;i<30;i++)await Promise.resolve()};
const ab=b=>b.buffer.slice(b.byteOffset,b.byteOffset+b.byteLength);
let accepted=0,rejected=0,frames=0,taps=0;
for(const [width,height,left,top] of [[320,480,20,100],[258,387,12,85]]){
 c('dd_render_touch',['number','number','number'],[45,450,1]);c('dd_render_touch',['number','number','number'],[45,450,0]);tick();
 let actual,expected,malformed=false,offline=false,network=0,time=0,touch=[],loop;
 const elements={status:{textContent:''},refresh:{},'test-view':{},'test-result':{},spec:{value:sample},display:{handlers:{},getContext:()=>({putImageData(i){actual=Buffer.from(i.data)}}),getBoundingClientRect:()=>({width,height,left,top}),setPointerCapture(){},addEventListener(k,fn){this.handlers[k]=fn}}};
 const fetch=async(path,options)=>{
   assert.equal(options.headers['X-DotDock-Bench'],'a'.repeat(32));
   if(path==='/frame'){if(offline)throw Error('test offline');const p=packet();frames++;
    if(malformed){malformed=false;return{ok:true,arrayBuffer:async()=>ab(p.bytes.subarray(0,-1))}}
    expected=p.expected;return{ok:true,arrayBuffer:async()=>ab(p.bytes)};
   }
   if(path==='/touch'){const b=Buffer.from(options.body),x=b.readUInt16LE(0),y=b.readUInt16LE(2),d=b[4];assert(x<320&&y<480&&d<=1);touch.push([x,y,d]);c('dd_render_touch',['number','number','number'],[x,y,d]);tick();return{ok:true}}
   if(path==='/view'){const ok=!!c('dd_render_view',['string'],[options.body]);tick();if(ok)accepted++;else rejected++;return{ok}}
   network++;throw Error('unexpected network');
 };
 const document={hidden:false,querySelector:sel=>elements[sel.slice(1)]};
 vm.runInNewContext(source,{document,fetch,performance:{now:()=>time},setInterval:fn=>{loop=fn},Uint8ClampedArray,Uint8Array,DataView,ImageData,TextEncoder,Math,Error,Promise});
 await flush();assert.match(elements.status.textContent,/ms frame/);
 const verify=()=>{assert.equal(digest(actual),digest(expected));return digest(actual)};
 const home=verify();
 const tap=async(x,y)=>{time+=250;let event={pointerId:1,clientX:left+(x+.5)*width/320,clientY:top+(y+.5)*height/480};
  elements.display.handlers.pointerdown(event);elements.display.handlers.pointerup(event);await flush();
  assert.deepEqual(touch.slice(-2),[[x,y,1],[x,y,0]]);taps++;return verify();
 };
 const apps=await tap(125,450);assert.notEqual(apps,home);
 const cost=await tap(150,204);assert.notEqual(cost,apps);
 const plus=await tap(230,350);assert.notEqual(plus,cost);
 assert.equal(await tap(80,350),cost);
 assert.equal(await tap(125,450),apps);
 assert.equal(await tap(45,450),home);
 // Transport corruption keeps the last frame; malformed ViewSpec intentionally displays native error.
 malformed=true;await elements.refresh.onclick();await flush();assert.match(elements.status.textContent,/unavailable/);assert.equal(digest(actual),home);
 await elements.refresh.onclick();await flush();assert.match(elements.status.textContent,/ms frame/);assert.equal(verify(),home);
 offline=true;await elements.refresh.onclick();await flush();assert.match(elements.status.textContent,/unavailable/);assert.equal(digest(actual),home);
 offline=false;await elements.refresh.onclick();await flush();assert.match(elements.status.textContent,/ms frame/);assert.equal(verify(),home);
 await elements['test-view'].onclick();await flush();assert.match(elements['test-result'].textContent,/Rendered/);const rendered=verify();assert.notEqual(rendered,home);
 elements.spec.value='{"version":2,"view_id":"bad","title":"Bad","nodes":[{"type":"script","code":"bad"}]}';
 await elements['test-view'].onclick();await flush();assert.match(elements['test-result'].textContent,/rejected/);const error=verify();assert.notEqual(error,rendered);
 elements.spec.value=sample;await elements['test-view'].onclick();await flush();assert.match(elements['test-result'].textContent,/Rendered/);assert.equal(verify(),rendered);
 await tap(45,450);
 // Hidden page stops automatic frame requests, local-only periodic refresh works again when visible.
 const n=frames;document.hidden=true;loop();await flush();assert.equal(frames,n);document.hidden=false;loop();await flush();assert.equal(frames,n+1);
 const start=touch.length;time+=250;
 const e={pointerId:2,clientX:left+width/2,clientY:top+height/2};elements.display.handlers.pointerdown(e);elements.display.handlers.pointercancel(e);elements.display.handlers.lostpointercapture(e);await flush();
 assert.equal(touch.length,start+2);assert.deepEqual(touch.slice(-2).map(x=>x[2]),[1,0]);
 assert.equal(network,0);
}
assert.equal(accepted,4);assert.equal(rejected,2);
console.log(JSON.stringify({mode:'exact firmware HTML script with local deterministic DOM adapter and actual native LVGL WASM',viewports:2,frames,taps,accepted,rejected,networkEgress:0,physicalHardware:false}));
