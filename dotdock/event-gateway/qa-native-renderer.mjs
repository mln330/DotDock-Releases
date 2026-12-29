// Local host-only QA display check. Exact v23 native LVGL renderer, no network,
// no microphone emulation, no audio, no user claim. Fixed module/wasm paths.
import fs from 'node:fs';
import {createHash} from 'node:crypto';
const local=new URL('./dotdock-renderer-v23.mjs',import.meta.url),mjs=fs.existsSync(local)?local:new URL('../../browser/dist/dotdock-renderer-v23.mjs',import.meta.url),wasm=new URL(mjs.href.replace(/\.mjs$/,'.wasm'));
const digest=b=>createHash('sha256').update(b).digest('hex');
export async function renderQA(view,expiresMs){
 if(!view||typeof view!=='object'||!Number.isSafeInteger(expiresMs)||Date.now()>=expiresMs)return false;
 try{
  const source=fs.readFileSync(mjs),binary=fs.readFileSync(wasm);
  if(digest(source)!=='875bb654309bbc918c96ed207d77ed048970db1ab949d8beee7b85a5b24fb516'||digest(binary)!=='74dcd6fa16c76ade79f00c426e23dfc39728e0c9e05a6255f796837357ade49c')return false;
  const {default:load}=await import(mjs);globalThis.ImageData=class{constructor(data){this.data=data}};
  let frame=null;
  const mod=await load({instantiateWasm(imports,receive){const compiled=new WebAssembly.Module(binary),instance=new WebAssembly.Instance(compiled,imports);receive(instance,compiled);return instance.exports;},canvas:{getContext(){return {putImageData(i){frame=Buffer.from(i.data)}}}}});
  const call=(name,types=[],args=[])=>mod.ccall(name,'number',types,args);
  call('dd_render_init');const raw=JSON.stringify(view);
  if(Buffer.byteLength(raw)>6144||call('dd_render_view',['string'],[raw])!==1)return false;
  call('dd_render_tick',['number'],[100]);
  if(!frame||frame.length!==320*480*4||Date.now()>=expiresMs)return false;
  console.log(JSON.stringify({stage:'qa_native_frame',pixels:320*480,sha256:createHash('sha256').update(frame).digest('hex')}));
  frame.fill(0);return true;
 }catch{return false}
}
