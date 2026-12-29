import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {performance} from 'node:perf_hooks';
import path from 'node:path';
import {pathToFileURL} from 'node:url';
const [renderer,worker,out,loopsRaw='160']=process.argv.slice(2);
if(!renderer||!worker||!out)throw Error('Usage: node dashboard-soak.mjs <renderer.mjs> <generic-worker.mjs> <outdir> [loops]');
const loops=Number(loopsRaw);
fs.mkdirSync(out,{recursive:true});
const sha=x=>createHash('sha256').update(x).digest('hex');
const mod=await import(pathToFileURL(path.resolve(renderer)));
const {specValid}=await import(pathToFileURL(path.resolve(worker)));
let frame,frames=0,egress=0;
globalThis.fetch=async()=>{egress++;throw Error('Network forbidden in offline soak test')};
globalThis.ImageData=class{constructor(data){this.data=data}};
const t0=performance.now();
let wasmMemory;
const m=await mod.default({instantiateWasm(imports,receive){const wasm=new WebAssembly.Module(fs.readFileSync(renderer.replace(/\.mjs$/,'.wasm')));const instance=new WebAssembly.Instance(wasm,imports);wasmMemory=Object.values(instance.exports).find(x=>x instanceof WebAssembly.Memory);receive(instance,wasm);return instance.exports;},canvas:{getContext(){return{putImageData(im){frame=im.data;frames++}}}}});
const initModuleMs=performance.now()-t0;
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a);
const tick=(ms=100)=>c('dd_render_tick',['number'],[ms]);
const init=performance.now();c('dd_render_init');tick();const initUiMs=performance.now()-init;
let seed=0x7b3f297a;
const rng=()=>{seed=(Math.imul(seed,1664525)+1013904223)>>>0;return seed;};
const number=(lo,hi)=>lo+rng()%(hi-lo+1);
const text=(text)=>({type:'text',text});
const metric=(label,value,unit)=>({type:'metric',label,value,...(unit?{unit}:{})});
const grid=(...children)=>({type:'grid',columns:2,children});
const hero=(icon,label,value,detail)=>({type:'hero',icon,label,value,detail});
const progress=(label,value,max=100)=>({type:'progress',label,value,max});
const chart=(label,names,scale=1)=>({type:'chart',label,points:names.map(x=>{const n=number(0,100);return{label:`${x} · ${n*scale}`,value:n}})});
const rows=(labels)=>({type:'rows',children:labels.map((label,i)=>({type:'row',icon:i%2?'check':'clock',label,primary:String(number(1,99)),secondary:'Demo'}))});
const pairs=labels=>({type:'pairs',children:labels.map(tag=>({type:'pair',tag,first_label:'Planned',first_value:String(number(1,99)),second_label:'Actual',second_value:String(number(1,99))}))});
const list=(...items)=>({type:'list',items});
const card=(title,...children)=>({type:'card',title,children});
const cases=[];
const add=(slug,title,nodes)=>cases.push({slug,view:{version:2,view_id:'demo-'+slug,title,nodes}});
add('greenhouse','Greenhouse status',[hero('sun','Air temperature','23 °C','Synthetic greenhouse sensor'),grid(metric('Humidity',63,'%'),metric('Soil moisture',42,'%')),chart('Humidity over day',['06h','09h','12h','15h','18h','21h'])]);
add('theater','Theater setup',[grid(metric('Screen',120,'in'),metric('Seats',6)),pairs(['Left channel','Center channel','Right channel']),text('Example calibration comparison')]);
add('sleep','Sleep trend',[hero('clock','Last night','7h 20m','Illustrative sleep data'),chart('Sleep score over week',['Mon','Tue','Wed','Thu','Fri','Sat','Sun'])]);
add('pet','Dog walk goals',[progress('Weekly distance',18,25),grid(metric('Walks',6),metric('Minutes',190)),rows(['Morning trail','Afternoon park','Evening walk'])]);
add('astronomy','Sky watch',[hero('partly','Demo cloud cover','32%','Not a live forecast'),chart('Clarity index',['19h','20h','21h','22h','23h','00h','01h','02h'])]);
add('travel','Trip comparison',[pairs(['Rail','Drive','Flight']),grid(metric('Budget left',325,'USD'),metric('Stops',3)),text('Illustrative only; check current routes.')]);
add('books','Reading tracker',[hero('check','Books finished','12 / 20','Example annual goal'),progress('Annual goal',12,20),list('Space opera','Mystery','Engineering','Fantasy')]);
add('music','Practice dashboard',[chart('Practice sessions / min',['M','T','W','T','F','S','S']),grid(metric('Today minutes',25),metric('Streak',14,'days'))]);
add('workshop','Filament inventory',[hero('material','Total material','3.1 kg','Synthetic workshop inventory'),rows(['PLA graphite','Bronze silk','PETG black','ASA white','TPU red']),progress('Spool reserve',48)]);
add('electricity','Power breakdown',[hero('power','Home energy','18.2 kWh','Illustrative daily consumption'),chart('Load / normalized',['HVAC','Kitchen','Lighting','Computer','Other']),grid(metric('Solar',6.5,'kWh'),metric('Grid',11.7,'kWh'))]);
add('cooking','Meal prep plan',[grid(metric('Portions',6),metric('Minutes',35)),card('Tonight',text('Mix ingredients first'),list('Set timer','Check temperature','Serve')),progress('Prep done',2,5)]);
add('garden','Planting planner',[rows(['Tomatoes','Radishes','Peppers','Basil','Rosemary']),text('Days and counts are examples'),pairs(['Seeds','Pots'])]);
add('inventory','Stockroom comparison',[pairs(['Fasteners','Paint','Electronics','Packaging','Wood','Tools']),text('Synthetic counts, not actual inventory.')]);
add('budget','Demo project budget',[hero('check','Projected total','$920','Synthetic estimates'),pairs(['Parts','Labor','Shipping']),progress('Budget used',92)]);
add('biking','Ride summary',[grid(metric('Distance',28,'km'),metric('Elevation',310,'m')),chart('Effort %',['Warmup','Hill 1','Flat','Hill 2','Return'])]);
add('weather','Mock local forecast',[hero('rain','Synthetic weather','10 °C','No live data'),rows(['Tomorrow morning','Tomorrow afternoon','Thursday evening']),chart('Rain chance %',['06h','12h','18h','00h'])]);
add('sports','Demo playoffs',[pairs(['Quarterfinal A','Quarterfinal B','Semifinal A','Final']),text('Synthetic team comparisons; not real scores.')]);
add('productivity','Focus summary',[hero('clock','Focus time','2h 12m','Synthetic work data'),chart('Focus score',['08h','09h','10h','11h','12h','13h']),progress('Daily target',74)]);
add('water','Water usage',[grid(metric('Today',43,'L'),metric('Goal',60,'L')),chart('Past 8 samples',['00h','03h','06h','09h','12h','15h','18h','21h']),text('Illustrative only.')]);
add('long-label','Long chart title that may truncate at corners',[pairs(['Calibration measurements','Long text wrap check']),chart('Comparative normalized percent values for all units',['Long example label A','Long example label B','Maximum'])]);
add('deep','Nested plan',[card('Daily overview',grid(metric('Done',5),metric('Pending',3)),card('See details',list('First step','Next step')),progress('Completion',5,8))]);
add('details','Expandable dashboard',[text('Tap a card for local details'),{type:'button',label:'Show details',action:'toggle-details',details:[chart('Example values',['A','B','C']),text('No network required.')]},metric('Items',3)]);
add('zero','Zero and max chart',[chart('All endpoints',['First','Second']),{type:'chart',label:'Fixed endpoint examples',points:[{label:'Empty',value:0},{label:'Full',value:100}]},progress('None',0),progress('All',100)]);
add('max-bounds','Large bounded composition',Array.from({length:3},(_,i)=>({type:'grid',columns:2,children:Array.from({length:8},(_,j)=>metric('Item '+(i*8+j+1),number(0,99999)))})));
const allCaptures={},success=[],fails=[],renderTimes=[],viewTimes=[];
const capture=(slug,theme)=>{assert.equal(frame.length,320*480*4);const tag=`${slug}-${theme}`;allCaptures[tag]=sha(frame);fs.writeFileSync(path.join(out,tag+'.rgba'),frame)};
function render(view){
 const before=performance.now(),pre=frames;
 const accepted=c('dd_render_view',['string'],[JSON.stringify(view)]);
 const supplied=performance.now();tick();
 const after=performance.now();
 return {accepted,ms:after-before,view: supplied-before,render:after-supplied,frameDelta:frames-pre};
}
for(const {slug,view} of cases){
 // both strict relay validation and native renderer, excluding only synthetic data.
 const strict=specValid(view);if(!strict){fails.push({slug,reason:'relay rejected intended valid view'});continue;}
 for(const theme of [0,1]){c('dd_render_theme',['number'],[theme]);const r=render(view);
 if(!r.accepted||!r.frameDelta){fails.push({slug,theme,r});continue;}
 success.push({slug,theme,...r});capture(slug,theme);
 }
}
const good=cases[0].view;
function invalid(label,mutation){const x=structuredClone(good);mutation(x);const raw=JSON.stringify(x);const server=specValid(x),native=c('dd_render_view',['string'],[raw]);return{label,server,native};}
const invalidResults=[
invalid('arbitrary HTML',v=>v.nodes[0].detail='<script>bad</script>'),
invalid('external URL',v=>v.nodes[0].detail='https://invalid.example'),
invalid('invalid chart high',v=>v.nodes[2].points[0].value=101),
invalid('invalid chart negative',v=>v.nodes[2].points[0].value=-1),
invalid('invalid chart floats',v=>v.nodes[2].points[0].value=1.5),
invalid('unexpected key',v=>v.nodes[0].url='external'),
invalid('unknown icon',v=>v.nodes[0].icon='arbitrary'),
invalid('invalid view identifier',v=>v.view_id='bad id'),
invalid('oversized title',v=>v.title='x'.repeat(49)),
invalid('oversized chart',v=>v.nodes[2].points=Array.from({length:9},()=>({label:'x',value:1}))),
invalid('unsupported line graph',v=>v.nodes[2].type='line-chart'),
invalid('missing chart label',v=>delete v.nodes[2].points[0].label),
invalid('unsupported version',v=>v.version=18),
invalid('attempt action',v=>v.nodes[2]={type:'button',label:'Run command',action:'command',details:[text('bad')]}),
];
const dup=JSON.stringify(good).replace('"version":2','"version":2,"version":1');
invalidResults.push({label:'duplicate raw version',server:'JSON object validator cannot see duplicate members',native:c('dd_render_view',['string'],[dup])});
const heapSize=()=>wasmMemory?.buffer.byteLength??null;
const heapInitial=heapSize(),heapTrace=[],soakFailures=[];
for(let i=0;i<loops;i++){
 const v=cases[i%cases.length].view;
 const r=render(v);if(!r.accepted)soakFailures.push(i);
 if(i>=16){renderTimes.push(r.ms);viewTimes.push(r.view);}
 if(i%20===0)heapTrace.push({iteration:i,wasmBytes:heapSize(),rssBytes:process.memoryUsage().rss});
}
const pct=(a,p)=>[...a].sort((x,y)=>x-y)[Math.floor((a.length-1)*p)];
const stats=a=>({n:a.length,p50_ms:pct(a,.5),p95_ms:pct(a,.95),p99_ms:pct(a,.99),max_ms:Math.max(...a)});
const receipt={scope:'Host WASM C++ LVGL 320x480 renderer + strict relay schema function. No model calls; data synthetic; no real ESP32, microphone, Wi-Fi, cloud bridge, or hardware timings measured.',wasmSha256:sha(fs.readFileSync(renderer.replace(/\.mjs$/,'.wasm'))),host:process.version,initModuleMs,initUiMs,designs:cases.length,successfulThemeRenders:success.length,fails,invalidResults,soak:{iterations:loops,failures:soakFailures,wholeView:stats(renderTimes),modelValidationAndWidgetConstruction:stats(viewTimes),heapInitial,heapFinal:heapSize(),heapTrace},frameCaptures:allCaptures,egress};
fs.writeFileSync(path.join(out,'cases.json'),JSON.stringify(cases,null,2));
fs.writeFileSync(path.join(out,'receipt.json'),JSON.stringify(receipt,null,2));
console.log(JSON.stringify({...receipt,frameCaptures:undefined,soak:{...receipt.soak,heapTrace:undefined}},null,2));
assert.equal(fails.length,0);assert.equal(soakFailures.length,0);assert.equal(egress,0);assert.ok(invalidResults.every(x=>x.native===0&&x.server!==true));
