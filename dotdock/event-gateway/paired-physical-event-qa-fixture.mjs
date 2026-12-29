import assert from 'node:assert/strict';
import {runPhysicalEventQA,expectedPhysicalDigest} from './paired-physical-event-qa.mjs';
const start=1800000000000,box='c'.repeat(32),rid='f'.repeat(32),cfg={mode:'separate_synthetic_fixture',siteOrigin:'https://synthetic.chatgpt.site',owner:'a'.repeat(64),scope:'b'.repeat(32),box,helperKey:'d'.repeat(64),reader:'e'.repeat(64),status:'1'.repeat(64),expires:start+120000,port:'COM3',sample:2};
const run=async({badDigest=false,denyEvent=false,badBox=false,noReply=false,config=cfg}={})=>{
 let now=start,calls=[],stages=[],reads=0;
 const helper=async({stage,box:b,key})=>{assert.equal(b,box);assert.equal(key.length,32);await stage('armed');assert.deepEqual(calls,['request']);if(denyEvent)return {stages:1,delivered:false};await stage('delivered');return {stages:2,delivered:true};};
 const board=async(port,c)=>{assert.equal(port,'COM3');assert.equal(c.box,box);assert.equal(c.reader,cfg.reader);assert.equal(c.status,cfg.status);assert.equal(c.last_seq,0);if('sample' in c){calls.push('request');return {state:'requested',request_id:rid};}calls.push('read');return {state:'rendered',sequence:1,virtual_pixels:153600,digest:badDigest?'0'.repeat(64):expectedPhysicalDigest(rid,2)};};
 const read=async()=>{reads++;if(noReply||reads===1)return null;return [1,badBox?'9'.repeat(32):box,1,start,start+120000,'2'.repeat(24),'33','4'.repeat(32)];};
 const p=runPhysicalEventQA(config,{now:()=>now,sleep:async ms=>{now+=ms},helper,board,read,stage:s=>stages.push(s)});
 return {p,calls,stages};
};
const good=await run();assert.equal((await good.p).state,'rendered');assert.deepEqual(good.calls,['request','read']);assert.deepEqual(good.stages,['provider_verification_accepted','physical_https_request_accepted','provider_event_accepted','encrypted_reply_visible','matching_native_render_ack']);
for(const opt of [{badDigest:true},{denyEvent:true},{badBox:true},{noReply:true},{config:{...cfg,mode:'real_device'}},{config:{...cfg,helperKey:cfg.reader}}]){const r=await run(opt);await assert.rejects(r.p);if(opt.denyEvent||opt.badBox||opt.noReply)assert.deepEqual(r.calls,['request']);}
console.log('PASS unattended one-shot physical QA orchestration; mocked provider and board only; no local publish, no stale/wrong-device receipt, no account mode or fallback.');
