import fs from 'node:fs';import assert from 'node:assert/strict';import {createHash} from 'node:crypto';import path from 'node:path';import {pathToFileURL} from 'node:url';import {performance} from 'node:perf_hooks';
const [rendererArg,workerArg,outArg,loopsArg="84"]=process.argv.slice(2);const iterations=Number(loopsArg);assert.ok(Number.isInteger(iterations)&&iterations>=84&&iterations<=20000,"bounded loop count 84–20000");const out=outArg||'.';fs.mkdirSync(out,{recursive:true});
const renderer=rendererArg?pathToFileURL(path.resolve(rendererArg)):new URL('./dist/dotdock-renderer.mjs',import.meta.url);
const worker=workerArg?pathToFileURL(path.resolve(workerArg)):new URL('./relay/generic-worker.mjs',import.meta.url);
const {default:load}=await import(renderer);const {specValid}=await import(worker);
globalThis.ImageData=class{constructor(data){this.data=data}};let frame,wasmMemory,egress=0;
globalThis.fetch=async()=>{egress++;throw Error('No network allowed in synthetic chart fixture')};
const m=await load({instantiateWasm(imports,receive){const wasm=new WebAssembly.Module(fs.readFileSync(new URL(renderer.href.replace(/\.mjs$/,'.wasm'))));const instance=new WebAssembly.Instance(wasm,imports);wasmMemory=Object.values(instance.exports).find(x=>x instanceof WebAssembly.Memory);receive(instance,wasm);return instance.exports;},canvas:{getContext(){return{putImageData(i){frame=Buffer.from(i.data)}}}}});
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a),tick=()=>c('dd_render_tick',['number'],[100]);
const touch=(x,y,d)=>c('dd_render_touch',['number','number','number'],[x,y,d]);
function swipe(x,y1,y2){touch(x,y1,1);for(let i=1;i<=15;i++){touch(x,Math.round(y1+(y2-y1)*i/15),1);tick()}touch(x,y2,0);tick()}
function shot(n){tick();fs.writeFileSync(path.join(out,n+'.rgba'),frame);return createHash('sha256').update(frame).digest('hex')}
const chart=(props={})=>({type:'chart',label:'Power trend (kW)',points:[{label:'Mon',value:25},{label:'Tue',value:60},{label:'Wed',value:35},{label:'Thu',value:80},{label:'Fri',value:50}],...props});
const view=(nodes)=>({version:2,view_id:'line-chart-test',title:'Weekly overview',nodes});
const native=v=>c('dd_render_view',['string'],[JSON.stringify(v)]);
const both=(v,ok,label)=>{assert.equal(specValid(v),ok,label+' relay');assert.equal(native(v),ok?1:0,label+' native')};
c('dd_render_init');
both(view([chart({style:'line',label:'Temperatures °F',points:[{label:'Lundi',value:25},{label:'Février',value:60}]})]),true,'displayable UTF-8');
const bars=view([chart()]);both(bars,true,'legacy bars');let original=shot('chart-legacy');
both(view([chart({style:'bar'})]),true,'explicit bars');assert.equal(shot('chart-explicit-bars'),original);
const simple=view([chart({style:'line'})]);both(simple,true,'default line');
const line=shot('chart-line-dark');assert.notEqual(line,original);
swipe(160,355,180);const end=shot('chart-line-values');assert.notEqual(end,line);
c('dd_render_theme',['number'],[1]);both(simple,true,'default line light');const light=shot('chart-line-light');assert.notEqual(light,line);
const signed=view([chart({style:'line',label:'Temperature (C)',min:-40,max:40,points:[{label:'06:00',value:-30},{label:'09:00',value:-8},{label:'12:00',value:5},{label:'15:00',value:21},{label:'18:00',value:19},{label:'21:00',value:-5}]})]);
both(signed,true,'signed range');shot('chart-signed-light');c('dd_render_theme',['number'],[0]);both(signed,true,'signed range dark');shot('chart-signed-dark');
const extreme=view([chart({style:'line',label:'Signed measurements',min:-100000,max:100000,points:[-100000,100000,-100000,100000,-100000,100000,-100000,100000]})]);both(extreme,true,'eight extreme values');shot('chart-extreme');
const ord=view([chart({style:'line',points:[1,{label:'Second',value:3},4]})]);both(ord,true,'mixed ordered labels');shot('chart-mixed');swipe(160,350,176);shot('chart-mixed-values');
const two=view([chart({style:'line',points:[0,100]})]);both(two,true,'two endpoints');shot('chart-two');
const flat=view([chart({style:'line',min:-100,max:100,points:[0,0,0,0]})]);both(flat,true,'flat series');shot('chart-flat');
const nested=view([{type:'grid',columns:2,children:[chart({style:'line',label:'Set A',points:[12,80,30,40,60,70,20,30]}),chart({style:'line',label:'Set B',min:1000,max:100000,points:[1000,80000,52000,100000]})]}]);
both(nested,true,'two-column charts');shot('chart-grid');c('dd_render_theme',['number'],[1]);both(nested,true,'grid light');shot('chart-grid-light');
const long=view([chart({style:'line',label:'A generic line chart with a long label and exact numeric values',min:-100000,max:100000,points:[{label:'Beginning of observation period',value:-100000},{label:'Final observation in the sample',value:100000}]})]);
both(long,true,'long labels');shot('chart-long');swipe(160,350,175);shot('chart-long-values');
const bad=[
 ['unknown style',{style:'scatter'}],['style null',{style:null}],['style number',{style:1}],['style caps',{style:'LINE'}],['style false',{style:false}],['line one point',{style:'line',points:[50]}],['empty',{style:'line',points:[]}],['nine points',{style:'line',points:Array(9).fill(50)}],
 ['below range',{style:'line',points:[-1,30]}],['above range',{style:'line',points:[20,101]}],['decimal',{style:'line',points:[0.5,30]}],['min alone',{style:'line',min:0}],['max alone',{style:'line',max:100}],['equal bounds',{style:'line',min:2,max:2,points:[2,2]}],['reversed',{style:'line',min:100,max:0}],['float bound',{style:'line',min:0.1,max:100}],['too low bound',{style:'line',min:-100001,max:100}],['too high bound',{style:'line',min:0,max:100001}],['value outside custom',{style:'line',min:-10,max:10,points:[-11,0]}],['bar custom bounds',{style:'bar',min:0,max:100}],['legacy custom bounds',{min:0,max:100}],['extra code',{style:'line',code:'x'}],['point extra',{style:'line',points:[0,{label:'Point',value:20,run:'x'}]}],['point value string',{style:'line',points:[0,{label:'Point',value:'20'}]}],['empty label',{style:'line',points:[0,{label:'',value:20}]}],['overlength label',{style:'line',points:[0,{label:'x'.repeat(33),value:20}]}],['URL label',{style:'line',points:[0,{label:'https://example.test',value:20}]}],['bare delimiter',{style:'line',label:'test ://'}],['tel scheme',{style:'line',points:[0,{label:'TEL:1',value:20}]}],['C1 control',{style:'line',label:'bad\u009f'}],['invisible mark',{style:'line',label:'bad\u200d'}],['format mark',{style:'line',label:'bad\u00ad'}],['supplementary format',{style:'line',label:'bad\u{e0001}'}],['min null',{style:'line',min:null,max:100}],['max null',{style:'line',min:0,max:null}]
];
for(const [label,props] of bad)both(view([chart(props)]),false,label);
const maxCharts=Array.from({length:8},(_,i)=>chart({style:'line',label:'Trend '+(i+1),points:[10,90,20,80,30,70,40,60]}));
both(view(maxCharts),true,'eight line chart budget');
both(view([{type:'card',children:maxCharts.slice(0,5)},{type:'card',children:maxCharts.slice(0,4)}]),false,'nine line chart budget');
assert.equal(c('dd_render_ptt_event'),0);
const times=[];let warmBytes=0,peakBytes=0;
for(let i=0;i<iterations;i++){
 const spec=i%3===0?view(maxCharts):i%3===1?signed:nested;const t=performance.now();
 assert.equal(native(spec),1);tick();times.push(performance.now()-t);
 if(i%5===0){swipe(160,355,180);swipe(160,180,355);}
 touch(42,449,1);touch(42,449,0);tick();
 const heap=wasmMemory.buffer.byteLength;if(i===11)warmBytes=heap;if(i>11)peakBytes=Math.max(peakBytes,heap);
}
assert.equal(egress,0);assert.equal(peakBytes,warmBytes,'no post-warmup WASM linear-memory growth');
const sorted=times.slice(12).sort((a,b)=>a-b),q=p=>Number(sorted[Math.floor((sorted.length-1)*p)].toFixed(3));
const receipt={iterations,postWarmupIterations:iterations-12,hostPresentationMs:{median:q(0.5),p95:q(0.95),max:q(1)},wasmLinearMemoryBytes:{warm:warmBytes,peak:peakBytes},networkCalls:egress,maximumLineCharts:8,maximumPointsPerChart:8};
fs.writeFileSync(path.join(out,'line-chart-receipt.json'),JSON.stringify(receipt,null,2)+'\n');console.log(JSON.stringify(receipt));
console.log('PASS 2 actual native themes, signed/default/flat/extreme/2-point/8-point/long/mixed/grid charts; unchanged bars; '+bad.length+' matched malformed rejects and no egress');
