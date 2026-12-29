import fs from 'node:fs';import assert from 'node:assert/strict';import {createHash} from 'node:crypto';import load from './dist/dotdock-renderer.mjs';
globalThis.ImageData=class{constructor(data){this.data=data}};let frame;const m=await load({canvas:{getContext(){return{putImageData(i){frame=Buffer.from(i.data)}}}}});
const c=(n,t=[],a=[])=>m.ccall(n,'number',t,a),tick=()=>c('dd_render_tick',['number'],[100]),touch=(x,y,d)=>c('dd_render_touch',['number','number','number'],[x,y,d]);
function tap(x,y){touch(x,y,1);touch(x,y,0);tick()}
function swipe(x,y1,y2){touch(x,y1,1);for(let i=1;i<=15;i++){touch(x,Math.round(y1+(y2-y1)*i/15),1);tick()}touch(x,y2,0);tick()}
function shot(n){tick();fs.writeFileSync(n+'.rgba',frame);return createHash('sha256').update(frame).digest('hex')}
const longTitle='Verify device hardware with latest assembly and firmware notes';
const longDetail='Start with the display and inspect connectors. Continue through the full physical acceptance checklist with the owner. FINAL VERDICT: OK.';
assert(longTitle.length<=64&&longDetail.length<=140);
c('dd_render_init');c('dd_render_status_link',['number'],[1]);
const completion={title:longTitle,detail:longDetail};
const s={version:1,work:Array.from({length:12},(_,i)=>({title:i===0?longTitle:'Work '+(i+1)+' long project title for scroll testing',detail:i===0?longDetail:'This is a detailed synthetic record for '+(i+1),blocked:i===0})),reminders:[],actions:[],reports:[],usage:null,
 completed:[completion,...Array.from({length:7},(_,i)=>({title:'Finished item number '+(i+2),detail:'Verified sample completion.'}))]};
const apply=()=>c('dd_render_status_snapshot',['string','number','number'],[JSON.stringify(s),60000,0]);
assert.equal(apply(),1);tap(160,241);const first=shot('activity-long-first');
tap(150,218);const detail=shot('activity-long-detail');assert.notEqual(first,detail);
swipe(160,311,150);const end=shot('activity-long-detail-end');assert.notEqual(end,detail);tap(260,402);const lastDetail=shot('activity-long-detail-final');tap(260,402);assert.equal(shot('activity-long-detail-clamp'),lastDetail);
tap(60,402);assert.equal(shot('activity-long-back'),first);
for(let i=0;i<10;i++)swipe(160,388,181);const last=shot('activity-long-last');assert.notEqual(last,first);
assert.equal(apply(),1);assert.equal(shot('activity-long-last-refresh'),last);tap(150,375);assert.notEqual(shot('activity-long-later-detail'),last);tap(160,402);assert.equal(shot('activity-long-later-back'),last);
tap(238,129);const completed=shot('activity-long-completed');tap(150,218);shot('activity-long-completed-detail');
swipe(160,311,150);tap(260,402);shot('activity-long-completed-detail-end');tap(60,402);assert.equal(shot('activity-long-completed-back'),completed);
for(let i=0;i<9;i++)swipe(160,388,181);const lastCompleted=shot('activity-long-completed-last');assert.notEqual(lastCompleted,completed);
c('dd_render_theme',['number'],[1]);shot('activity-long-completed-last-light');tap(85,129);shot('activity-long-first-light');tap(150,218);shot('activity-long-detail-light');
swipe(160,311,150);tap(260,402);shot('activity-long-detail-end-light');
assert.equal(c('dd_render_ptt_event'),0);
console.log('PASS bounded signed-in-shaped synthetic 12+8 records, actual touch drag to list end, refresh retention, long item detail, theme, no actions.');
