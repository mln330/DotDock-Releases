// Strict optional read-only idle model; no arbitrary screen/actions/private IDs.
const E=new TextEncoder(),exact=(x,k)=>x&&typeof x==='object'&&!Array.isArray(x)&&Object.keys(x).sort().join(',')===k.slice().sort().join(',');
const MIN=1577836800000,MAX=4102444800000,DAY=86400000;
export const IdleTTL=7200000,IdleScope='dotdock-idle-cards-readonly-v1';
export const IdleAction='action-daily-aggregates',IdlePublic='public-interest-glance';
export const IdleTopics=['technology','making','science','outdoors','books','sports','general'];
export const idleBit=c=>c===IdleAction?1:c===IdlePublic?2:0;
export const idleTopics=t=>Array.isArray(t)&&t.length>=1&&t.length<=IdleTopics.length&&t.every((x,i)=>IdleTopics.includes(x)&&t.indexOf(x)===i)&&IdleTopics.filter(x=>t.includes(x)).join(',')===t.join(',');
export const validIdleTime=t=>Number.isSafeInteger(t)&&t>=MIN&&t<MAX;
const count=x=>x===null||Number.isSafeInteger(x)&&x>=0&&x<=9999;
const clean=(s,max)=>typeof s==='string'&&s.trim()===s&&s.length>0&&E.encode(s).length<=max&&!/[\p{C}<>{}\[\]@]/u.test(s)&&!/(?:https?:|javascript:|file:|data:|mailto:|www\.|\b(?:password|api[_ -]?key|access[_ -]?token|private[_ -]?key|bearer)\s*[:=]|\b(?:sk-[A-Za-z0-9_-]{10,}|[A-Fa-f0-9]{32,})|\b\d{1,3}(?:\.\d{1,3}){3}\b)/i.test(s);
const date=s=>typeof s==='string'&&/^\d{4}-\d{2}-\d{2}$/.test(s)&&Number.isFinite(Date.parse(s+'T00:00:00Z'))&&new Date(s+'T00:00:00Z').toISOString().slice(0,10)===s;
const nextDate=s=>new Date(Date.parse(s+'T00:00:00Z')+DAY).toISOString().slice(0,10);
function calendar(zone){
 if(typeof zone!=='string'||zone.length>48||!(zone==='UTC'||zone==='PT'||/^[A-Za-z0-9_+-]+(?:\/[A-Za-z0-9_+-]+){1,2}$/.test(zone)))return null;
 try{return new Intl.DateTimeFormat('en-CA',{timeZone:zone==='PT'?'America/Los_Angeles':zone,year:'numeric',month:'2-digit',day:'2-digit',hour:'2-digit',minute:'2-digit',second:'2-digit',hourCycle:'h23'})}catch{return null}
}
function midnight(cal,ms,day){
 const f=Object.fromEntries(cal.formatToParts(new Date(ms)).map(x=>[x.type,x.value]));
 return ms%1000===0&&[f.year,f.month,f.day].join('-')===day&&f.hour==='00'&&f.minute==='00'&&f.second==='00';
}
const common=['id','kind','observed_ms','expires_ms'];
export function idleCardKey(c){return c.kind==='headline'?['headline',c.headline,c.publisher,c.published_ms].join('\n'):c.kind==='idea'?['idea',c.topic,c.title,c.detail].join('\n'):['trend','metric'].includes(c.kind)?[c.kind,c.metric].join('\n'):c.kind}
export function validIdlePayload(v,issued,mask,topics){
 if(!validIdleTime(issued)||!Number.isSafeInteger(mask)||mask<1||mask>3||!Array.isArray(topics)||!exact(v,['version','cards'])||v.version!==1||!Array.isArray(v.cards)||v.cards.length>6)return false;
 const ids=new Set(),keys=new Set(),types={trend:0,metric:0,headline:0,idea:0};
 for(const c of v.cards){
  if(!c||typeof c!=='object'||Array.isArray(c)||typeof c.id!=='string'||!/^[a-f0-9]{16}$/.test(c.id)||ids.has(c.id)||!validIdleTime(c.observed_ms)||!validIdleTime(c.expires_ms)||c.observed_ms>issued||c.expires_ms<=issued)return false;
  ids.add(c.id);
  if(c.kind==='trend'){
   if(!(mask&1)||++types.trend>2||!exact(c,[...common,'metric','tz','days'])||!['action-lifecycle','recorded-work-completions'].includes(c.metric)||c.expires_ms>c.observed_ms+IdleTTL||!Array.isArray(c.days)||c.days.length!==7)return false;
   const cal=calendar(c.tz);if(!cal)return false;
   let prev=null;
   for(const d of c.days){
    if(!exact(d,['date','start_ms','end_ms','opened','closed'])||!date(d.date)||!validIdleTime(d.start_ms)||!validIdleTime(d.end_ms)||![23,24,25].includes((d.end_ms-d.start_ms)/3600000)||!count(d.opened)||!count(d.closed)||(c.metric==='action-lifecycle'?(d.opened===null)!==(d.closed===null):d.opened!==null)||!midnight(cal,d.start_ms,d.date)||!midnight(cal,d.end_ms,nextDate(d.date))||prev&&(prev.end_ms!==d.start_ms||nextDate(prev.date)!==d.date))return false;prev=d;
   }
   if(!(prev.start_ms<=c.observed_ms&&c.observed_ms<prev.end_ms))return false;
  }else if(c.kind==='metric'){
   if(!(mask&1)||++types.metric>1||!exact(c,[...common,'metric','value'])||c.metric!=='open-user-actions'||!Number.isSafeInteger(c.value)||c.value<0||c.value>9999||c.expires_ms>c.observed_ms+IdleTTL)return false;
  }else if(c.kind==='headline'){
   if(!(mask&2)||++types.headline>2||!exact(c,[...common,'topic','headline','why','publisher','published_ms'])||!topics.includes(c.topic)||!clean(c.headline,100)||!clean(c.why,88)||!clean(c.publisher,32)||!validIdleTime(c.published_ms)||c.published_ms>c.observed_ms||c.observed_ms-c.published_ms>DAY||c.expires_ms>c.observed_ms+12*3600000||c.expires_ms>c.published_ms+DAY)return false;
  }else if(c.kind==='idea'){
   if(!(mask&2)||++types.idea>2||!exact(c,[...common,'topic','title','detail'])||!topics.includes(c.topic)||!clean(c.title,72)||!clean(c.detail,100)||c.expires_ms>c.observed_ms+DAY)return false;
  }else return false;
  const key=idleCardKey(c);if(keys.has(key))return false;keys.add(key);
 }
 return E.encode(JSON.stringify(v)).length<=4096;
}
