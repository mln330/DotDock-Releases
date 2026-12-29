import fs from "node:fs";
import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const [asset,prefix]=process.argv.slice(2);
globalThis.ImageData=class {constructor(data){this.data=data}};
let frame;
const factory=(await import(pathToFileURL(asset))).default;
const m=await factory({instantiateWasm(imports,receive){const wasm=new WebAssembly.Module(fs.readFileSync(asset.replace(/\.mjs$/,'.wasm')));const inst=new WebAssembly.Instance(wasm,imports);receive(inst,wasm);return inst.exports;},canvas:{getContext(){return{putImageData(i){frame=Buffer.from(i.data)}}}}});
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a),tick=()=>c('dd_render_tick',['number'],[100]);
const touch=(x,y,d)=>c('dd_render_touch',['number','number','number'],[x,y,d]);
const shot=(p)=>{tick();assert.equal(frame.length,320*480*4);fs.writeFileSync(p+'.rgba',frame)};
const view={version:2,view_id:'row-qa',title:'Planet comparison',nodes:[{type:'chart',style:'line',label:'Diameter (km)',min:0,max:15000,points:[{label:'Earth',value:12742},{label:'Venus',value:12104},{label:'Mars',value:6779}]},{type:'rows',children:[{type:'row',icon:'clock',label:'Earth',primary:'12,742 km',secondary:'Rocky'},{type:'row',icon:'check',label:'Venus',primary:'12,104 km',secondary:'Rocky'},{type:'row',icon:'check',label:'Mars',primary:'6,779 km',secondary:'Rocky'}]}]};
c('dd_render_init');
for(const theme of [0,1]){
 c('dd_render_theme',['number'],[theme]);
 assert.equal(c('dd_render_view',['string'],[JSON.stringify(view)]),1);shot(prefix+'-'+theme);
 touch(160,374,1);for(let i=1;i<=20;i++){touch(160,374-9*i,1);tick()}touch(160,194,0);shot(prefix+'-'+theme+'-scrolled');
}
console.log('PASS actual row dashboard in both themes, before/after touch scroll');
