import assert from 'node:assert/strict';
import vm from 'node:vm';
import {randomBytes} from 'node:crypto';
import {portalJS,signinJS} from './pair-ui.mjs';
const now=1798500000000, key='dd-pair-public-offer-v1', origin='https://fixture-protected.chatgpt.site';
const compact=(expiry)=>{const b=randomBytes(88);b[0]=1;b[17]=4;b.writeUIntBE(expiry,82,6);return b.toString('base64url')};
const a=compact(now+300000),b=compact(now+290000),expired=compact(now-1000),long=compact(now+340000);
const fake=(hash,storage=new Map())=>{
 const elements=new Map(),location={origin,pathname:'/pair',hash};return {ctx:{
  Date:{now:()=>now},location,history:{replaceState:(_a,_b,path)=>{assert.equal(path,'/pair');location.hash=''}},
  sessionStorage:{setItem:(k,v)=>storage.set(k,v),getItem:k=>storage.get(k)??null,removeItem:k=>storage.delete(k)},
  atob,btoa,document:{getElementById:id=>{if(!elements.has(id))elements.set(id,{value:""});return elements.get(id)}},
  setTimeout:()=>{},confirm:()=>false,URL},elements,storage}
};
const first=fake('#dd1='+a);vm.runInNewContext(signinJS,first.ctx);assert.equal(first.storage.get(key),a);assert.equal(first.ctx.location.hash,'');
const signedIn=fake('',first.storage);vm.runInNewContext(portalJS,signedIn.ctx);assert.equal(signedIn.elements.get('offer').value,a);assert(!signedIn.storage.has(key));
for(const wrong of [expired,long,'not-public-offer']){
 const f=fake('#dd1='+wrong,new Map([[key,a]]));vm.runInNewContext(signinJS,f.ctx);assert(!f.storage.has(key));
}
const stale=fake('',new Map([[key,expired]]));vm.runInNewContext(portalJS,stale.ctx);assert(!stale.elements.has('offer'));assert(!stale.storage.has(key));
const rescanned=fake('#dd1='+b,new Map([[key,a]]));vm.runInNewContext(portalJS,rescanned.ctx);assert.equal(rescanned.elements.get('offer').value,b);assert(!rescanned.storage.has(key));
const blocked=fake('#dd1='+a);blocked.ctx.sessionStorage={getItem(){throw Error()},setItem(){throw Error()},removeItem(){throw Error()}};
assert.doesNotThrow(()=>vm.runInNewContext(signinJS,blocked.ctx));assert(!blocked.storage.size);
console.log('PASS same-tab public pairing offer preserved across simulated sign-in redirect, cleared on consumption, malformed/expired/overlong offer and blocked storage safe, rescans supersede stale offers.');
