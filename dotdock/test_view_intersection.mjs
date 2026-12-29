import fs from 'node:fs';
import {pathToFileURL} from 'node:url';
import {spawnSync} from 'node:child_process';
import assert from 'node:assert/strict';
const [workerPath,native,fixturePath]=process.argv.slice(2);
const {specValid}=await import(pathToFileURL(workerPath));
const sample=JSON.parse(fs.readFileSync(fixturePath));
const cases=[['same material JSON',sample,true],['decimal metric',{version:1,view_id:'sample-decimal',title:'SAMPLE: Decimal',nodes:[{type:'metric',label:'Pilot',value:4.2,unit:'mm'}]},true],['recursive details',{version:1,view_id:'sample-details',title:'SAMPLE: Details',nodes:[{type:'button',label:'More',action:'toggle-details',details:[{type:'metric',label:'Pilot',value:4.2,unit:'mm'},{type:'text',text:'Sample detail'}]}]},true]];
const bad=structuredClone(sample);bad.nodes[2].details='legacy details string';cases.push(['legacy string rejected',bad,false]);
for(const [name,node] of [['external URL',{type:'text',text:'https://example.invalid'}],['remote code',{type:'html',text:'script'}],['unknown action',{type:'button',label:'Send',action:'email',details:[]}],['huge numeric metric',{type:'metric',label:'Huge',value:1e10}]])cases.push([name,{version:1,view_id:'sample-bad',title:'SAMPLE: Bad',nodes:[node]},false]);
for(const [name,spec,expected] of cases){const json=JSON.stringify(spec);assert.equal(specValid(JSON.parse(json)),expected,'server: '+name);const result=spawnSync(native,[],{input:json,encoding:'utf8'});assert.equal(result.status===0,expected,'native: '+name+' '+result.stderr);console.log('PASS shared exact bytes: '+name);}
console.log('PASS '+cases.length+' shared server/native intersection vectors; no network or credentials');
