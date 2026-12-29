// Exact browser decoder vs actual native DotDock renderer capture. No model/device/network.
import assert from 'node:assert/strict';
import fs from 'node:fs';
import vm from 'node:vm';
import load from '../../browser/dist/dotdock-renderer-v23.mjs';
const html=fs.readFileSync(new URL('./main/screen.html',import.meta.url),'utf8');
const source=html.slice(html.indexOf('function decodeFrame(raw){'),html.indexOf('async function refresh(){'));
const decode=vm.runInNewContext(source+'\ndecodeFrame',{DataView,Uint8ClampedArray,Uint8Array,Error});
let rgba;
globalThis.ImageData=class{constructor(data){this.data=data}};
const render=await load({canvas:{getContext(){return{putImageData(frame){rgba=Buffer.from(frame.data)}}}},instantiateWasm(imports,receive){
 const module=new WebAssembly.Module(fs.readFileSync(new URL('../../browser/dist/dotdock-renderer-v23.wasm',import.meta.url)));
 const instance=new WebAssembly.Instance(module,imports);receive(instance,module);return instance.exports;
}});
render.ccall('dd_render_init','number',[],[]);assert.equal(rgba.length,320*480*4);
const packet=[],expected=new Uint8ClampedArray(320*480*4);
for(let y=0;y<480;y+=12){
 const h=Math.min(12,480-y),tile=Buffer.alloc(8+320*h*2);
 [0,y,320,h].forEach((v,i)=>tile.writeUInt16LE(v,i*2));
 for(let i=0;i<320*h;i++){
  const v=(y*320+i)*4,rr=Math.round(rgba[v]*31/255),g=Math.round(rgba[v+1]*63/255),b=Math.round(rgba[v+2]*31/255);
  tile.writeUInt16LE((rr<<11)|(g<<5)|b,8+i*2);
  expected[v]=rr*255/31;expected[v+1]=g*255/63;expected[v+2]=b*255/31;expected[v+3]=255;
 }
 packet.push(tile);
}
const bytes=Buffer.concat(packet),ab=b=>b.buffer.slice(b.byteOffset,b.byteOffset+b.byteLength);
assert.deepEqual(decode(ab(bytes)).data,expected);
assert.deepEqual(decode(ab(Buffer.concat([...packet].reverse()))).data,expected);
assert.throws(()=>decode(ab(bytes.subarray(0,-1))),/invalid tile/);
assert.throws(()=>decode(ab(Buffer.concat([...packet.slice(0,-1),packet[0]]))),/duplicate pixel/);
assert.throws(()=>decode(ab(Buffer.concat(packet.slice(0,-1)))),/incomplete frame/);
const invalid=Buffer.from(bytes);invalid.writeUInt16LE(321,4);assert.throws(()=>decode(ab(invalid)),/invalid tile/);
console.log('PASS exact native frame through streamed tile protocol and browser decoder; 40 tiles, 307520 bytes, malformed frames rejected');
