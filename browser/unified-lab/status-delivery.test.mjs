import assert from 'node:assert/strict';
import {test} from 'node:test';
import {makeStatusDelivery} from './status-delivery.mjs';
function fixture(){
 let current=100000,applies=0,clears=0,next=0,scheduled=new Map(),result=1;
 const d=makeStatusDelivery({now:()=>current,apply(){applies++;return result;},clear(){clears++;},setTimer(fn,ms){scheduled.set(++next,{fn,end:current+ms});return next;},cancelTimer(id){scheduled.delete(id);}});
 const row=(pub=100000,end=160000,raw='{"version":1}')=>({state:'ready',published_ms:pub,expires_ms:end,snapshot_json:raw});
 return {d,row,report:()=>({applies,clears}),fail:()=>result=0, advance(ms){current+=ms;for(const [i,v] of scheduled)if(v.end<=current){scheduled.delete(i);v.fn();}}};
}
test('same receipt 100 repeated GETs performs one apply and one expiry',()=>{let x=fixture();assert.equal(x.d.accept(x.row()),'applied');for(let i=0;i<100;i++){x.advance(100);assert.equal(x.d.accept(x.row()),'unchanged')}assert.deepEqual(x.report(),{applies:1,clears:0});x.advance(50000);assert.deepEqual(x.report(),{applies:1,clears:1});});
test('changed content and newer receipt render immediately',()=>{let x=fixture();x.d.accept(x.row());x.advance(1000);assert.equal(x.d.accept(x.row(101000,170000,'{"version":1,"n":2}')),'applied');x.advance(59000);assert.deepEqual(x.report(),{applies:2,clears:0});x.advance(10000);assert.equal(x.report().clears,1)});
test('reset drops dedupe and restores same receipt safely',()=>{let x=fixture();x.d.accept(x.row());x.d.reset();assert.equal(x.d.accept(x.row()),'applied');assert.deepEqual(x.report(),{applies:2,clears:1})});
test('rejects expiry, future timestamp, older update and oversized UTF8',()=>{for(const row of [x=>x.row(100000,99999),x=>x.row(102000,160000),x=>x.row(100000,160000,'é'.repeat(4000))]){let x=fixture();assert.equal(x.d.accept(row(x)),'invalid');assert.deepEqual(x.report(),{applies:0,clears:1})}let x=fixture();x.d.accept(x.row());assert.equal(x.d.accept(x.row(99000,160000)),'invalid');assert.equal(x.report().clears,1)});
test('rejected native view clears and does not cache',()=>{let x=fixture();x.fail();assert.equal(x.d.accept(x.row()),'invalid');assert.equal(x.d.accept(x.row()),'invalid');assert.deepEqual(x.report(),{applies:2,clears:2})});
