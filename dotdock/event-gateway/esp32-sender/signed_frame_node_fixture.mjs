// Test-only fixture: exact existing Node signer against C wire framing.
// No real secret, callback, DNS, network or model work.
import {sign,eventEnvelope} from '../node-callback-offline.mjs';
import {createHmac, timingSafeEqual} from 'node:crypto';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
const bin=process.argv[2];
assert(bin,'pass prebuilt test CLI');
const key=Buffer.alloc(32,0x5a);
const sub={id:'sub_'+'1'.repeat(64),secret:'whsec_'+key.toString('base64')};
const t=1798064000000;
const fixtures=[
 ['msg_verification_'+'2'.repeat(32),{type:'verification',challenge:'3'.repeat(48)}],
 ['evt_'+'4'.repeat(32),eventEnvelope('5'.repeat(32),'evt_'+'4'.repeat(32),t)]
];
for(const [id,obj] of fixtures){
 const {body,headers}=sign(sub,id,obj,t);
 const p=spawnSync(bin,[String(body.length),headers['webhook-id'],headers['webhook-timestamp'],headers['webhook-signature'],headers['X-MCP-Subscription-Id']],{encoding:'utf8'});
 assert.equal(p.status,0,p.stderr);
 const lines=p.stdout.split('\r\n');
 assert.equal(lines[0],'POST /opaque/challenge HTTP/1.1');
 assert.deepEqual(lines.slice(-2),['','']);
 const parsed=Object.fromEntries(lines.slice(1,-2).map(l=>[l.slice(0,l.indexOf(':')).toLowerCase(),l.slice(l.indexOf(':')+1).trim()]));
 for(const [name,value] of Object.entries(headers))assert.equal(parsed[name.toLowerCase()],value);
 const computed=createHmac('sha256',key).update(id+'.'+headers['webhook-timestamp']+'.').update(body).digest();
 assert(timingSafeEqual(computed,Buffer.from(parsed['webhook-signature'].slice(3),'base64')));
}
console.log('PASS: exact Node signer -> C HTTP wire for signed challenge and opaque event, synthetic key only');
