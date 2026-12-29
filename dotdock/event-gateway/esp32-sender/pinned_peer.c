#include "pinned_peer.h"
#include <string.h>
#define V4(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
static bool in(uint32_t a,uint32_t base,unsigned bits){return (a>>(32-bits))==(base>>(32-bits));}
bool dd_public_ipv4(uint32_t a){
    static const struct {uint32_t base;unsigned bits;} blocked[]={
        {V4(0,0,0,0),8},{V4(10,0,0,0),8},{V4(100,64,0,0),10},
        {V4(127,0,0,0),8},{V4(168,63,129,16),32},{V4(169,254,0,0),16},
        {V4(172,16,0,0),12},{V4(192,0,0,0),24},{V4(192,0,2,0),24},
        {V4(192,88,99,0),24},{V4(192,168,0,0),16},{V4(198,18,0,0),15},
        {V4(198,51,100,0),24},{V4(203,0,113,0),24},{V4(224,0,0,0),4},{V4(240,0,0,0),4}
    };
    for(size_t i=0;i<sizeof(blocked)/sizeof(blocked[0]);++i)if(in(a,blocked[i].base,blocked[i].bits))return false;
    return true;
}
bool dd_select_pin(const uint32_t *answers,size_t n,bool non_v4_seen,uint32_t *pin){
    if(!pin)return false;
    *pin=0;
    if(!answers||!n||n>8||non_v4_seen)return false;
    for(size_t i=0;i<n;++i)if(!dd_public_ipv4(answers[i]))return false;
    *pin=answers[0];return true;
}
static bool lower(char c){return c>='a'&&c<='z';}
static bool digit(char c){return c>='0'&&c<='9';}
bool dd_callback_hostname(const char *h,const char *trusted){
    if(!h||!trusted)return false;
    size_t n=strnlen(h,254),t=strnlen(trusted,254);
    if(n<3||n>253||n!=t||memcmp(h,trusted,n)!=0)return false;
    size_t label=0,dots=0,last=0;
    for(size_t i=0;i<n;++i){
        char c=h[i];
        if(c=='.'){if(!label||h[i-1]=='-')return false;dots++;label=0;last=i+1;continue;}
        if(!(lower(c)||digit(c)||c=='-')||(!label&&c=='-')||++label>63)return false;
    }
    return dots>0&&label>0&&h[n-1]!='-'&&lower(h[last]);
}
