const E=new TextEncoder(), exact=(a,k)=>a&&typeof a==='object'&&!Array.isArray(a)&&Object.keys(a).sort().join(',')===k.slice().sort().join(',');
const icons=new Set(['sun','partly','cloud','rain','snow','storm','fog','mixed','unknown','check','clock','material','queue','power']);
export const publicText=(v,max)=>typeof v==='string'&&v.trim().length>0&&E.encode(v).length<=max&&!/[\u0000-\u001f\u007f-\u009f<>{}\[\]@\u202a-\u202e\u2066-\u2069]/u.test(v)&&!/(?:https?:|javascript:|file:|data:|mailto:|www\.)/i.test(v);
export function publicView(v,req){
 if(!exact(v,['title','nodes'])||!publicText(v.title,64)||!Array.isArray(v.nodes)||v.nodes.length<1||v.nodes.length>4)throw Error('denied');
 for(const n of v.nodes){
  if(n?.type==='hero'){if(!exact(n,['type','icon','label','value','detail'])||!icons.has(n.icon)||!publicText(n.label,64)||!publicText(n.value,24)||!publicText(n.detail,64))throw Error('denied')}
  else if(n?.type==='rows'){if(!exact(n,['type','children'])||!Array.isArray(n.children)||n.children.length<1||n.children.length>6)throw Error('denied');for(const r of n.children)if(!exact(r,['type','icon','label','primary','secondary'])||r.type!=='row'||!icons.has(r.icon)||!publicText(r.label,30)||!publicText(r.primary,24)||!publicText(r.secondary,24))throw Error('denied')}
  else throw Error('denied');
 }
 return {version:2,view_id:'voice-'+req,title:v.title,nodes:[{type:'text',text:'Public information'},...v.nodes]};
}
