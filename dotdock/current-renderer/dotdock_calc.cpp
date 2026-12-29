#include "wisp/shell/dotdock_calc.hpp"
#include "wisp/base/json.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>
namespace wisp::shell::dotdock {
namespace {
constexpr int64_t max_milli=1000000000LL;
constexpr double max_value=1000000.0;
const Value* get(const Value& v,std::string_view k){return v.find(k);}
std::string str(const Value& v,std::string_view k){auto* p=get(v,k);return p&&p->type()==Value::Type::String?p->as_string():std::string{};}
bool integer(const Value& v,std::string_view k,int64_t& out){auto* p=get(v,k);if(!p||p->type()!=Value::Type::Int)return false;out=p->as_int();return true;}
bool exact(const Value& v,std::initializer_list<std::string_view> keys){if(v.type()!=Value::Type::Map||v.as_map().size()!=keys.size())return false;for(auto k:keys)if(!get(v,k))return false;return true;}
bool key_ok(std::string_view s,size_t limit=24){return!s.empty()&&s.size()<=limit&&std::all_of(s.begin(),s.end(),[](unsigned char c){return(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-';});}
bool text_ok(std::string_view s,size_t limit,bool empty=false){if((s.empty()&&!empty)||s.size()>limit||s.find_first_of("<>@")!=s.npos||s.find("://")!=s.npos)return false;std::string lower;for(unsigned char c:s){if(c<32||c>126)return false;lower+=static_cast<char>(c>='A'&&c<='Z'?c+32:c);}return lower.find("javascript:")==lower.npos&&lower.find("data:")==lower.npos&&lower.find("file:")==lower.npos&&lower.find("mailto:")==lower.npos&&lower.find("www.")==lower.npos;}
bool within(int64_t n){return n>=-max_milli&&n<=max_milli;}
struct Range{double lo,hi;};
bool finite(Range r){return std::isfinite(r.lo)&&std::isfinite(r.hi)&&r.lo<=r.hi&&r.lo>=-max_value&&r.hi<=max_value;}
using Ranges=std::map<std::string,Range>;
// RPN whitelist with conservative interval validation. No formula recursion, references only input fields.
bool evaluate(const Value& v,const Ranges& inputs,Range& result){
 if(v.type()!=Value::Type::List||v.as_list().empty()||v.as_list().size()>15)return false;
 std::array<Range,8> stack{};size_t n=0,ops=0;
 auto push=[&](Range r){if(n==stack.size()||!finite(r))return false;stack[n++]=r;return true;};
 for(auto& token:v.as_list()){
  if(exact(token,{"ref"})){auto i=inputs.find(str(token,"ref"));if(i==inputs.end()||!push(i->second))return false;continue;}
  if(exact(token,{"const_milli"})){int64_t x;if(!integer(token,"const_milli",x)||!within(x)||!push({x/1000.0,x/1000.0}))return false;continue;}
  if(token.type()!=Value::Type::String||n<2||++ops>7)return false;
  auto op=token.as_string();auto b=stack[--n],a=stack[--n];Range r{};
  if(op=="add")r={a.lo+b.lo,a.hi+b.hi};else if(op=="sub")r={a.lo-b.hi,a.hi-b.lo};
  else if(op=="mul"||op=="div"){
   if(op=="div"&&b.lo<=0&&b.hi>=0)return false; // all permitted future values must avoid zero division
   std::array<double,4> q=op=="mul"?std::array<double,4>{a.lo*b.lo,a.lo*b.hi,a.hi*b.lo,a.hi*b.hi}:std::array<double,4>{a.lo/b.lo,a.lo/b.hi,a.hi/b.lo,a.hi/b.hi};
   auto p=std::minmax_element(q.begin(),q.end());r={*p.first,*p.second};
  }else return false;
  if(!push(r))return false;
 }
 if(n!=1||ops==0)return false;
 result=stack[0];return true;
}
std::string format(double x,int decimals,const std::string& unit){char b[40];if(std::abs(x)<0.5*std::pow(10.0,-decimals))x=0;std::snprintf(b,sizeof(b),"%.*f",decimals,x);return std::string(b)+(unit.empty()?"":" "+unit);}
// Deliberately strict duplicate-key scan for v3. Fixed ASCII field names, no escaped member names.
struct Scanner{
 std::string_view s;size_t i=0;
 void ws(){while(i<s.size()&&(s[i]==' '||s[i]=='\r'||s[i]=='\n'||s[i]=='\t'))++i;}
 bool take(char c){ws();if(i>=s.size()||s[i]!=c)return false;++i;return true;}
 bool quoted(std::string* key=nullptr){if(!take('"'))return false;size_t start=i;while(i<s.size()){char c=s[i++];if(c=='"'){if(key){auto raw=s.substr(start-1,i-start+1);if(raw.find("\\u0000")!=raw.npos)return false;auto decoded=from_json(raw,2);if(!decoded||decoded.value().type()!=Value::Type::String)return false;*key=decoded.value().as_string();if(std::any_of(key->begin(),key->end(),[](unsigned char b){return b<32||b==127;}))return false;}return true;}if(c=='\\'){if(i>=s.size())return false;++i;}}return false;}
 bool value(int depth){if(depth>14)return false;ws();if(i>=s.size())return false;char c=s[i];if(c=='"')return quoted();if(c=='{'){++i;std::set<std::string> keys;ws();if(take('}'))return true;do{std::string k;if(!quoted(&k)||!keys.insert(k).second||!take(':')||!value(depth+1))return false;if(take('}'))return true;}while(take(','));return false;}if(c=='['){++i;if(take(']'))return true;do{if(!value(depth+1))return false;if(take(']'))return true;}while(take(','));return false;}size_t start=i;while(i<s.size()&&s[i]!=','&&s[i]!=']'&&s[i]!='}'&&s[i]!=' '&&s[i]!='\r'&&s[i]!='\n'&&s[i]!='\t')++i;return i>start;}
};
Result<void> invalid(){return Result<void>::err(ErrorCode::InvalidArgument,"invalid local v3 app");}
}
bool calc_unique_json_keys(std::string_view s){Scanner scan{s};if(!scan.value(0))return false;scan.ws();return scan.i==s.size();}
void CalcModel::clear(){id_.clear();spec_=Value{};inputs_.clear();formulas_.clear();}
Result<void> CalcModel::load(const Value& spec){
 int64_t version=0;if(!exact(spec,{"version","view_id","title","nodes"})||!integer(spec,"version",version)||version!=3||!key_ok(str(spec,"view_id"),48)||!text_ok(str(spec,"title"),40))return invalid();
 auto* ns=get(spec,"nodes");if(!ns||ns->type()!=Value::Type::List||ns->as_list().empty()||ns->as_list().size()>8)return invalid();
 std::map<std::string,Input> inputs;std::map<std::string,Formula> formulas;std::set<std::string> seen;Ranges ranges;
 for(auto& n:ns->as_list()){
  auto type=str(n,"type");if(type=="heading"||type=="text"){if(!exact(n,{"type","text"})||!text_ok(str(n,"text"),100))return invalid();continue;}
  auto k=str(n,"key");int64_t decimals;if(!key_ok(k)||!seen.insert(k).second||!text_ok(str(n,"label"),28)||(!get(n,"unit")||get(n,"unit")->type()!=Value::Type::String||!text_ok(str(n,"unit"),10,true))||!integer(n,"decimals",decimals)||decimals<0||decimals>3)return invalid();
  if(type=="input"){
   int64_t lo,hi,step,initial;if(inputs.size()>=4||!exact(n,{"type","key","label","unit","decimals","min_milli","max_milli","step_milli","value_milli"})||!integer(n,"min_milli",lo)||!integer(n,"max_milli",hi)||!integer(n,"step_milli",step)||!integer(n,"value_milli",initial)||!within(lo)||!within(hi)||!within(step)||!within(initial)||lo>=hi||step<=0||initial<lo||initial>hi||(hi-lo)%step||(initial-lo)%step||(hi-lo)/step>1000)return invalid();
   constexpr int scales[]={1000,100,10,1};auto scale=scales[decimals];if(lo%scale||hi%scale||step%scale||initial%scale)return invalid();
   if(format(lo/1000.0,int(decimals),str(n,"unit")).size()>9||format(hi/1000.0,int(decimals),str(n,"unit")).size()>9)return invalid();
   inputs.emplace(k,Input{lo,hi,step,initial,initial,int(decimals),str(n,"unit")});ranges.emplace(k,Range{lo/1000.0,hi/1000.0});
  }else if(type=="formula"){
   if(formulas.size()>=3||!exact(n,{"type","key","label","unit","decimals","tokens"})||!get(n,"tokens"))return invalid();
   formulas.emplace(k,Formula{*get(n,"tokens"),int(decimals),str(n,"unit")});
  }else return invalid();
 }
 if(inputs.empty()||formulas.empty())return invalid();
 for(const auto& [k,f]:formulas){Range r;if(!evaluate(f.tokens,ranges,r)||format(r.lo,f.decimals,f.unit).size()>14||format(r.hi,f.decimals,f.unit).size()>14)return invalid();}
 // Preserve only identical complete app definitions, not renamed labels or changed presentation.
 const bool same=id_==str(spec,"view_id")&&spec_==spec;
 if(same)for(auto& [k,i]:inputs)i.value=inputs_.at(k).value;
 id_=str(spec,"view_id");spec_=spec;inputs_=std::move(inputs);formulas_=std::move(formulas);return Result<void>::ok();
}
bool CalcModel::can_adjust(std::string_view key,int d)const{auto i=inputs_.find(std::string(key));return i!=inputs_.end()&&(d==1||d==-1)&&i->second.value+d*i->second.step>=i->second.lo&&i->second.value+d*i->second.step<=i->second.hi;}
bool CalcModel::adjust(std::string_view k,int d){if(!can_adjust(k,d))return false;auto& i=inputs_.at(std::string(k));i.value+=d*i.step;return true;}
std::string CalcModel::formatted(std::string_view k)const{auto i=inputs_.find(std::string(k));if(i!=inputs_.end())return format(i->second.value/1000.0,i->second.decimals,i->second.unit);auto f=formulas_.find(std::string(k));if(f==formulas_.end())return "Unavailable";Ranges r;for(auto& [key,input]:inputs_)r.emplace(key,Range{input.value/1000.0,input.value/1000.0});Range value;if(!evaluate(f->second.tokens,r,value))return "Unavailable";return format(value.lo,f->second.decimals,f->second.unit);}
}
