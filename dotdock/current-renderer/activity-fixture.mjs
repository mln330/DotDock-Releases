import fs from 'node:fs';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import load from './dist/dotdock-renderer.mjs';
globalThis.ImageData=class{constructor(data){this.data=data}};
let frame;
const m=await load({canvas:{getContext(){return{putImageData(i){frame=Buffer.from(i.data)}}}}});
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a),tick=(ms=100)=>c('dd_render_tick',['number'],[ms]);
const touch=(x,y,d)=>c('dd_render_touch',['number','number','number'],[x,y,d]);
function tap(x,y){touch(x,y,1);touch(x,y,0);tick()}
function swipe(x,y1,y2){touch(x,y1,1);for(let i=1;i<=12;i++){touch(x,Math.round(y1+(y2-y1)*i/12),1);tick()}touch(x,y2,0);tick()}
function shot(n){tick();fs.writeFileSync(n+'.rgba',frame);return createHash('sha256').update(frame).digest('hex')}
c('dd_render_init');c('dd_render_status_link',['number'],[1]);
const s={version:1,work:[
 {title:'Plan workshop layout',detail:'Compare work surface options for the new project.',blocked:false},
 {title:'Confirm new display',detail:'Owner approval is needed to proceed.',blocked:true},
 {title:'Review print material',detail:'Check material conditions.',blocked:false},
 {title:'Prepare a report',detail:'Gather the remaining test results.',blocked:false}],reminders:[],actions:[],reports:[],usage:null};
const completed=[{title:'Validate test dashboard',detail:'All six offline checks passed.'},{title:'Document setup steps',detail:'Prepared a versioned setup guide.'},...Array.from({length:6},(_,i)=>({title:'Finished work '+(i+3),detail:'Verified completed fixture '+(i+3)}))];
const apply=(v,ttl=60000)=>c('dd_render_status_snapshot',['string','number','number'],[JSON.stringify(v),ttl,0]);
assert.equal(apply(s),1);const home=shot('activity-old-home');
tap(160,241);const active=shot('activity-current');tap(240,129);const missing=shot('activity-missing');
assert.notEqual(active,missing);assert.equal(apply({...s,completed:null}),1);assert.equal(shot('activity-null'),missing);
assert.equal(apply({...s,completed:[]}),1);assert.notEqual(shot('activity-empty'),missing);
assert.equal(apply({...s,completed}),1);const complete=shot('activity-completed');assert.notEqual(complete,missing);
assert.equal(apply({...s,completed:[...completed,{title:'extra',detail:'extra'}]}),0);assert.equal(shot('activity-invalid'),complete);
assert.equal(apply({...s,completed:[{title:'Bad',detail:'Bad',execute:'no'}]}),0);assert.equal(shot('activity-invalid-extra'),complete);
tap(43,449);assert.equal(shot('activity-home-no-completion-count'),home);tap(160,241);
tap(150,218);const blocker=shot('activity-blocker-detail');assert.notEqual(blocker,active);
tap(155,403);assert.equal(shot('activity-back-active'),active);
tap(240,129);assert.equal(shot('activity-tab-completed'),complete);
tap(150,218);let detail=shot('activity-completed-detail');assert.notEqual(detail,complete);
assert.equal(apply({...s,completed}),1);assert.equal(shot('activity-detail-refresh'),detail);
assert.equal(apply({...s,completed:completed.slice(1)}),1);assert.notEqual(shot('activity-detail-removed'),detail);
tap(155,403);assert.equal(apply({...s,completed}),1);assert.equal(shot('activity-restored'),complete);
swipe(160,388,179);const scrolled=shot('activity-completed-scroll');assert.notEqual(scrolled,complete);
assert.equal(apply({...s,completed}),1);assert.equal(shot('activity-completed-scroll-refresh'),scrolled);
c('dd_render_theme',['number'],[1]);shot('activity-completed-light-scrolled');tap(90,129);shot('activity-current-light');tap(240,129);shot('activity-completed-light');
assert.equal(apply({...s,completed},1000),1);tick(1100);assert.notEqual(shot('activity-expired'),complete);
assert.equal(apply({...s,completed}),1);c('dd_render_status_clear');const cleared=shot('activity-cleared');
assert.equal(shot('activity-cleared-again'),cleared);c('dd_render_status_link',['number'],[0]);assert.equal(apply({...s,completed}),0);
assert.equal(c('dd_render_ptt_event'),0);
console.log('PASS actual WASM native Activity in-progress and Completed tabs; owner status, read-only item details, refresh, scroll, removal, expiry, schema rejects, light theme and no outbound actions.');
