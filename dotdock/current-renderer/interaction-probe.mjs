import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import path from 'node:path';
import {pathToFileURL} from 'node:url';
const [renderer,fixtures,out]=process.argv.slice(2);
fs.mkdirSync(out,{recursive:true});
const cases=JSON.parse(fs.readFileSync(fixtures)).map(x=>[x.slug,x.view]);
const byName=Object.fromEntries(cases);
globalThis.ImageData=class{constructor(data){this.data=data}};
let frame;const m=await (await import(pathToFileURL(path.resolve(renderer)))).default({canvas:{getContext(){return {putImageData(im){frame=Buffer.from(im.data)}}}}});
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a);
const tick=(ms=50)=>c('dd_render_tick',['number'],[ms]);
const touch=(x,y,pressed)=>c('dd_render_touch',['number','number','number'],[x,y,pressed]);
const sha=()=>createHash('sha256').update(frame.subarray(320*4*78,320*4*420)).digest('hex');
function swipe(dir){const y=dir==='up'?370:180;touch(160,y,1);tick();for(let i=1;i<=9;i++){touch(160,y+(dir==='up'?-20:20)*i,1);tick()}touch(160,y+(dir==='up'?-180:180),0);for(let j=0;j<8;j++)tick(100);}
function tap(x,y){touch(x,y,1);tick();touch(x,y,0);tick(500);}
function view(name){assert.equal(c('dd_render_view',['string'],[JSON.stringify(byName[name])]),1,name);tick(500);}
const capture=n=>fs.writeFileSync(path.join(out,n+'.rgba'),frame);
c('dd_render_init');
let passes=0;
for(let theme of [0,1]){
 c('dd_render_theme',['number'],[theme]);
 for(let name of ['astronomy','max-bounds','inventory','water','long-label']){
  view(name);const before=sha();capture(name+'-'+theme+'-top');
  for(let i=0;i<15;i++)swipe('up');
  const bottom=sha();capture(name+'-'+theme+'-bottom');assert.notEqual(before,bottom,name+' scroll must move');
  for(let i=0;i<5;i++)swipe('up');
  capture(name+'-'+theme+'-bottom-clamp');assert.equal(sha(),bottom,name+' down-end clamp');
  for(let i=0;i<20;i++)swipe('down');
  capture(name+'-'+theme+'-restored');assert.equal(sha(),before,name+' top restoration');
  passes++;
 }
 view('details');const before=sha();tap(120,185);const expanded=sha();assert.notEqual(before,expanded,'details opens');capture('details-'+theme+'-opened');tap(120,185);assert.equal(sha(),before,'details closes');passes++;
}
console.log(`PASS ${passes} native C++/LVGL touch interactions. Five long dashboards in both themes scroll down to fixed bottom, clamp and restore initial frame; expandable view opens and closes in both themes.`);
