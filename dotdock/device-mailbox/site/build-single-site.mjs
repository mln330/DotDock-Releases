// Deterministic dependency-free ESM packaging for the single-file Worker
// hosting contract. The source graph is deliberately closed; unknown imports
// or exports fail instead of quietly pulling external dependencies.
import fs from 'node:fs';import path from 'node:path';import {fileURLToPath} from 'node:url';
const root=path.dirname(fileURLToPath(import.meta.url));const out=process.argv[2];if(!out)throw Error('Specify Worker output path');
const modules=['pairing-crypto.mjs','pairing-store.mjs','pairing-routes.mjs','owner-pairing-web.mjs','paired-event-outbox.mjs','paired-mailbox.mjs','paired-event-dispatch.mjs','paired-event-coordinator.mjs','paired-event-control.mjs'];const names=new Map(modules.map((m,i)=>[m,'__dd_module_'+i]));
function imports(src,available){return src.replace(/^import\s*\{([^}]+)\}\s*from\s*'\.\/([^']+)'\s*;\s*$/gm,(_,fields,file)=>{if(!available.has(file))throw Error('Unexpected dependency '+file);return `const {${fields}}=${names.get(file)};`;});}
let available=new Set(),chunks=[];
for(const m of modules){let src=imports(fs.readFileSync(path.join(root,m),'utf8'),available),exports=[];
 src=src.replace(/^export\s*\{([^}]+)\}\s*;\s*$/gm,(_,fields)=>{for(const f of fields.split(',')){if(!/^[A-Za-z_$][\w$]*$/.test(f.trim()))throw Error('Unexpected export');exports.push(f.trim());}return '';});
 src=src.replace(/^export\s+(async\s+function|function|const|class)\s+([A-Za-z_$][\w$]*)/gm,(_,kind,name)=>{exports.push(name);return `${kind} ${name}`;});
 if(/^\s*(import|export)\b/m.test(src)||!exports.length||new Set(exports).size!==exports.length)throw Error('Unsupported module '+m);
 chunks.push(`const ${names.get(m)}=(()=>{\n${src}\nreturn {${exports.join(',')}};\n})();`);available.add(m);
}
const worker=imports(fs.readFileSync(path.join(root,'worker.mjs'),'utf8'),available);if(/^\s*import\b/m.test(worker)||!/^export default \{/m.test(worker))throw Error('Unsupported worker');
fs.mkdirSync(path.dirname(path.resolve(out)),{recursive:true});fs.writeFileSync(out,chunks.join('\n')+'\n'+worker);console.log('Built single-file Worker');
