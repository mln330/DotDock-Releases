import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';
import {makeQaUsbRenderer} from './qa-usb-renderer.mjs';
const rid='2'.repeat(32),view={version:2,view_id:'public-qa',title:'Public comparison',nodes:[{type:'text',text:'Synthetic only'}]};
const raw='{"nodes":[{"text":"Synthetic only","type":"text"}],"title":"Public comparison","version":2,"view_id":"public-qa"}';
const hash=createHash('sha256').update(raw).digest('hex'),meta={requestId:rid,viewDigest:hash};
let n=0,stages=[];
const response=()=>({state:'rendered',request_id:rid,digest:hash,virtual_pixels:153600});
let now=1000;
const make=(f=async arg=>{n++;assert.equal(arg.port,'COM7');assert.equal(arg.raw.toString(),raw);assert.equal(arg.requestId,rid);assert(arg.timeoutMs<=15000);return response()})=>makeQaUsbRenderer({port:'COM7',now:()=>now,send:f,stage:x=>stages.push(x)});
const ok=make();assert.equal(await ok(view,12000,meta),true);assert.equal(await ok(view,12000,meta),false);assert.equal(n,1);assert.deepEqual(stages,['qa_board_virtual_frame']);
for(const wrong of [{requestId:'x',viewDigest:hash},{requestId:rid,viewDigest:'f'.repeat(64)}])assert.equal(await make()(view,12000,wrong),false);
assert.equal(await make()(view,1100,meta),false);
for(const wrong of [{...response(),request_id:'3'.repeat(32)},{...response(),digest:'f'.repeat(64)},{...response(),virtual_pixels:153599},{...response(),state:'accepted'},null]){const m=make(async()=>wrong);assert.equal(await m(view,12000,meta),false);assert.equal(await m(view,12000,meta),false);}
const late=make(async()=>{now=12001;return response()});assert.equal(await late(view,12000,meta),false);
assert.throws(()=>makeQaUsbRenderer({port:'http://example.invalid'}),/usb_port/);
assert.throws(()=>makeQaUsbRenderer({port:'COM7;whoami'}),/usb_port/);
console.log('PASS exact canonical bytes, request/digest/virtual pixel receipt, explicit port, no retries/late ack');

now=1000;stages=[];
const native={state:'rendered',request_id:rid,digest:hash,native_snapshot_pixels:153600,native_snapshot_sha256:'6'.repeat(64)};
const panel=(rec)=>makeQaUsbRenderer({port:'COM7',now:()=>now,physical:true,send:async arg=>{assert.equal(arg.physical,true);return rec},stage:x=>stages.push(x)});
const physicalOk=panel(native);assert.equal(await physicalOk(view,12000,meta),true);assert.equal(await physicalOk(view,12000,meta),false);
assert.deepEqual(stages,['qa_board_native_snapshot']);
for(const bad of [response(),{...native,virtual_pixels:153600},{...native,native_snapshot_pixels:153599},{...native,native_snapshot_sha256:'bad'},{...native,digest:'f'.repeat(64)}])assert.equal(await panel(bad)(view,12000,meta),false);
assert.equal(await make(async()=>native)(view,12000,meta),false);
assert.throws(()=>makeQaUsbRenderer({port:'COM7',physical:'yes'}),/usb_port/);
console.log('PASS panel native snapshot route, wrong renderer identity rejected both directions');
