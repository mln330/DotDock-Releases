// Exact allowlisted native Home status schema. This function does not read any
// account records. The trusted owner-authenticated Dot must supply requested
// brief/work/reminder data, never tokens, credentials or raw private records.
const E=new TextEncoder();
const exact=(o,keys)=>o&&typeof o==='object'&&!Array.isArray(o)&&Object.keys(o).sort().join(',')===keys.slice().sort().join(',');
const text=(v,n)=>typeof v==='string'&&E.encode(v).length>=1&&E.encode(v).length<=n&&!/[\u0000-\u001f\u007f\u202a-\u202e\u2066-\u2069]/u.test(v)&&!/:\/\/|javascript:|(?:api[_ -]?key|access[_ -]?token|password|bearer)\s*[:=]/i.test(v);
const list=(v,n,f)=>v===null||Array.isArray(v)&&v.length<=n&&v.every(f);
const int=(v,a,b)=>Number.isSafeInteger(v)&&v>=a&&v<=b;
const detail=(x,n=140)=>text(x.title,64)&&text(x.detail,n);
export function validOwnerStatus(v){
 if(!v||!(exact(v,['version','work','reminders','actions','reports','usage'])||exact(v,['version','work','reminders','actions','reports','usage','completed']))||v.version!==1)return false;
 if(!list(v.work,12,x=>exact(x,['title','detail','blocked'])&&detail(x)&&typeof x.blocked==='boolean'))return false;
 if('completed'in v&&!list(v.completed,8,x=>exact(x,['title','detail'])&&detail(x)))return false;
 if(!list(v.reminders,12,x=>exact(x,['title','when','urgency'])&&text(x.title,64)&&text(x.when,80)&&int(x.urgency,0,2)))return false;
 if(!list(v.actions,12,x=>exact(x,['title','detail','due'])&&detail(x)&&typeof x.due==='boolean'))return false;
 if(!list(v.reports,12,x=>exact(x,['title','summary','detail'])&&text(x.title,64)&&text(x.summary,140)&&text(x.detail,1024)))return false;
 if(v.usage!==null&&!(exact(v.usage,['label','percent','reset_seconds'])&&text(v.usage.label,22)&&int(v.usage.percent,0,100)&&int(v.usage.reset_seconds,1,31*86400)))return false;
 return E.encode(JSON.stringify(v)).length<=6144;
}
