import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {randomBytes} from 'node:crypto';
import {keysFromEnrollment,seal} from './opaque-status.mjs';
const exe=process.argv[2],now=1_800_000_000_000,box='a'.repeat(32),k=keysFromEnrollment(randomBytes(32),box),wrong=keysFromEnrollment(randomBytes(32),box);
const raw='{"version":1,"sample":"Synthetic only — native crypto interop"}',e=seal(k,7,now,now+60000,raw);
const wire=(e)=>JSON.stringify([e.version,e.box,e.seq,e.issued,e.expires,e.iv,e.cipher,e.tag]);
function run(w,key=k.status,when=now,last=6,b=box){return spawnSync(exe,[key.toString('hex'),b,String(when),String(last)],{input:w+'\n',encoding:'utf8'});}
const good=run(wire(e));assert.equal(good.status,0);assert.equal(good.stdout,raw);
for(const r of [run(wire(e),wrong.status),run(wire(e),k.status,now,7),run(wire(e),k.status,now+60001),run(wire({...e,seq:8})),run(wire({...e,tag:'0'.repeat(32)})),run(wire({...e,expires:now+100000})),run(wire(e),k.status,now,6,'b'.repeat(32)),run(wire(e).slice(0,-1)),run('[]'),run('x'.repeat(14001)),run(wire(e),k.status,0)]){assert.equal(r.status,1);assert.equal(r.stdout,'');}
const max='a'.repeat(6800),large=seal(k,8,now,now+60000,max),long=run(wire(large));assert.equal(long.status,0);assert.equal(long.stdout.length,6800);
console.log('PASS Node-to-native crypto interop: exact UTF-8, 11 corrupt/foreign/replay/expiry rejects, 6800-byte bound and failure wipe');
