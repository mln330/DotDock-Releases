// Config only via bounded non-echoing stdin pipe. Stages contain no secrets.
import {runPhysicalEventQA} from './paired-physical-event-qa.mjs';
const start=Date.now(),chunks=[];let len=0;
try{
 if(process.stdin.isTTY)throw Error('pipe_required');
 for await(const chunk of process.stdin){len+=chunk.length;if(len>2048)throw Error('input_bounds');chunks.push(chunk);}
 const raw=Buffer.concat(chunks);let config;
 try{config=JSON.parse(raw.toString('utf8'));}finally{raw.fill(0);for(const chunk of chunks)chunk.fill(0);}
 const result=await runPhysicalEventQA(config,{stage:name=>console.log(JSON.stringify({stage:name,elapsed_ms:Date.now()-start}))});
 console.log(JSON.stringify({...result,elapsed_ms:Date.now()-start}));
}catch{console.log(JSON.stringify({state:'failed',elapsed_ms:Date.now()-start}));process.exitCode=1;}
