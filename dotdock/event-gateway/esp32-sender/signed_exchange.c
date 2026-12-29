#include "signed_exchange.h"
#include <string.h>
#include <ctype.h>

static bool same(const uint8_t *s,size_t n,const char *key){
    if(n!=strlen(key))return false;
    for(size_t i=0;i<n;++i)if(tolower((unsigned char)s[i])!=key[i])return false;
    return true;
}
bool dd_response_metadata(const uint8_t *wire,size_t n,dd_exchange_result *result){
    if(!result)return false;
    *result=(dd_exchange_result){0};
    size_t off,len;
    if(!dd_read_response(wire,n,&off,&len))return false;
    size_t p=0;while(p+1<off && !(wire[p]=='\r'&&wire[p+1]=='\n'))p++;
    bool has_type=false,json=false;
    for(p+=2;p+1<off;){
        size_t end=p;while(end+1<off&&!(wire[end]=='\r'&&wire[end+1]=='\n'))end++;
        if(end==p)break;
        size_t colon=p;while(colon<end&&wire[colon]!=':')colon++;
        if(same(wire+p,colon-p,"content-type")){
            if(has_type)return false;
            has_type=true;
            size_t a=colon+1,b=end;
            while(a<b&&wire[a]==' ')a++;
            while(b>a&&wire[b-1]==' ')b--;
            json=same(wire+a,b-a,"application/json")||
                 same(wire+a,b-a,"application/json; charset=utf-8")||
                 same(wire+a,b-a,"application/json;charset=utf-8");
        }
        p=end+2;
    }
    *result=(dd_exchange_result){.status=(wire[9]-'0')*100u+(wire[10]-'0')*10u+wire[11]-'0',
        .json=json,.body_offset=off,.body_length=len};
    return true;
}
static bool alive(const dd_exchange_io *io,int64_t deadline){return io->now_us(io->context)<deadline;}
static bool send_all(const dd_exchange_io *io,const uint8_t *p,size_t n,int64_t deadline){
    while(n&&alive(io,deadline)){
        int got=io->write(io->context,p,n);
        if(!alive(io,deadline))return false;
        if(got==-2){io->yield_tick(io->context);continue;}
        if(got<=0||(size_t)got>n)return false;
        p+=got;n-=(size_t)got;
    }
    return n==0&&alive(io,deadline);
}
bool dd_signed_exchange(const dd_signed_request *r,const dd_exchange_io *io,int64_t deadline,
                        dd_exchange_scratch *s,dd_exchange_result *out){
    if(!out)return false;
    *out=(dd_exchange_result){0};
    if(!s||!r||!r->body||!io||!io->now_us||!io->yield_tick||!io->write||!io->read||!alive(io,deadline))return false;
    size_t h=0;
    if(!dd_make_signed_post(s->header,sizeof s->header,&h,r->host,r->trusted_host,r->path,r->trusted_path,
                            r->body_length,r->id,r->timestamp,r->signature,r->subscription))return false;
    if(!send_all(io,(const uint8_t *)s->header,h,deadline)||!send_all(io,r->body,r->body_length,deadline))return false;
    size_t used=0;
    while(used<sizeof s->response&&alive(io,deadline)){
        int n=io->read(io->context,s->response+used,sizeof s->response-used);
        if(!alive(io,deadline))return false;
        if(n==-2){io->yield_tick(io->context);continue;}
        if(n<=0||(size_t)n>sizeof s->response-used)return false;
        used+=(size_t)n;
        if(dd_response_metadata(s->response,used,out))return true;
    }
    return false;
}
