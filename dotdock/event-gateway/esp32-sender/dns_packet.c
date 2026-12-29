#include "dns_packet.h"
#include <string.h>
#define NAME_CAP 254u
#define RR_CAP 32u
static uint16_t be16(const uint8_t*p){return ((uint16_t)p[0]<<8)|p[1];}
static void put16(uint8_t*p,unsigned v){p[0]=(uint8_t)(v>>8);p[1]=(uint8_t)v;}
bool dd_dns_public_v6(const uint8_t a[16]){
    if(!a||(a[0]&0xe0)!=0x20)return false;
    const uint16_t first=be16(a),second=be16(a+2);
    return !(first==0x2001&&((second&0xfe00)==0||second==0x0db8))&&
           first!=0x2002&&first!=0x3ffe&&!(first==0x3fff&&(second&0xf000)==0);
}
bool dd_dns_query(uint8_t*w,size_t cap,size_t*n,uint16_t id,const char*host,uint16_t type){
    if(!n)return false;
    *n=0;if(!w||!dd_callback_hostname(host,host)||(type!=1&&type!=28))return false;
    size_t len=strlen(host);if(cap<len+18)return false;
    memset(w,0,12);put16(w,id);put16(w+2,0x0100);put16(w+4,1);
    size_t p=12,start=0;
    for(size_t i=0;i<=len;i++)if(host[i]=='.'||host[i]=='\0'){w[p++]=(uint8_t)(i-start);memcpy(w+p,host+start,i-start);p+=i-start;start=i+1;}
    w[p++]=0;put16(w+p,type);put16(w+p+2,1);*n=p+4;return true;
}
/* Read a compressed name without forward pointers, excessive jumps or oversized labels.
 * Position refers to bytes consumed at the initial RR; decoded pointer targets are bounded. */
static bool name(const uint8_t*w,size_t n,size_t *pos,char out[NAME_CAP]){
    size_t p=*pos,used=0,consumed=0;unsigned hops=0;bool jumped=false;
    while(p<n){
        uint8_t k=w[p++];
        if(!k){if(!jumped)consumed=p;if(!consumed)return false;out[used]=0;*pos=consumed;return true;}
        if((k&0xc0)==0xc0){if(p>=n||++hops>16)return false;const size_t to=((k&63)<<8)|w[p++];if(to<12||to>=p-2)return false;if(!jumped)consumed=p;jumped=true;p=to;continue;}
        if(k>63||p+k>n||used+(used?1:0)+k>=NAME_CAP)return false;
        if(used)out[used++]='.';
        for(unsigned j=0;j<k;j++){char c=(char)w[p++];if(c>='A'&&c<='Z')c=(char)(c+32);if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='-'))return false;out[used++]=c;}
    }return false;
}
typedef struct {char owner[NAME_CAP],target[NAME_CAP];} cname;
typedef struct {char owner[NAME_CAP];uint8_t bytes[16];} address;
bool dd_dns_parse(const uint8_t*w,size_t n,uint16_t id,const char*host,uint16_t type,dd_dns_answers*out){
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!w||n<12||n>DD_DNS_WIRE_CAP||!dd_callback_hostname(host,host)||(type!=1&&type!=28)||be16(w)!=id)return false;
    uint16_t flags=be16(w+2),qd=be16(w+4),an=be16(w+6),ns=be16(w+8),ar=be16(w+10);
    // QR response, standard opcode, no TC, no error. Non-empty complete answers only.
    if(!(flags&0x8000)||(flags&0x7800)||(flags&0x0200)||(flags&0x000f)||qd!=1||an==0||an>RR_CAP||ns>RR_CAP||ar>RR_CAP)return false;
    char owner[NAME_CAP];size_t p=12;if(!name(w,n,&p,owner)||strcmp(owner,host)||p+4>n||be16(w+p)!=type||be16(w+p+2)!=1)return false;p+=4;
    // Fixed arrays, bounded 512-byte packet. Store only offsets/names needed to validate chain.
    cname aliases[4];address ips[DD_DNS_ANSWERS];size_t aliases_n=0,ips_n=0;
    for(size_t i=0;i<(size_t)an+ns+ar;i++){
        if(!name(w,n,&p,owner)||p+10>n)return false;
        uint16_t t=be16(w+p),cls=be16(w+p+2),rdlen=be16(w+p+8);p+=10;if(p+rdlen>n)return false;
        if(i<an){
            if(cls!=1)return false;
            if(t==5){
                if(aliases_n>=4)return false;
                size_t tmp=p;
                if(!name(w,n,&tmp,aliases[aliases_n].target)||tmp!=p+rdlen||!dd_callback_hostname(owner,owner)||!dd_callback_hostname(aliases[aliases_n].target,aliases[aliases_n].target))return false;
                memcpy(aliases[aliases_n].owner,owner,strlen(owner)+1);aliases_n++;
            }else if(t==type){
                const size_t want=type==1?4:16;if(rdlen!=want||ips_n>=DD_DNS_ANSWERS)return false;
                if(type==1){uint32_t ipv4=((uint32_t)w[p]<<24)|((uint32_t)w[p+1]<<16)|((uint32_t)w[p+2]<<8)|w[p+3];if(!dd_public_ipv4(ipv4))return false;}
                else if(!dd_dns_public_v6(w+p))return false;
                memset(&ips[ips_n],0,sizeof ips[ips_n]);memcpy(ips[ips_n].owner,owner,strlen(owner)+1);memcpy(ips[ips_n].bytes,w+p,want);ips_n++;
            }else return false;
        }
        p+=rdlen;
    }
    if(p!=n||!ips_n)return false;
    // Follow all CNAMEs from asked host, exactly one edge per name, no cycles or unrelated answers.
    const char*terminal=host;bool used[4]={0};size_t edges=0;
    for(;;){int edge=-1;for(size_t i=0;i<aliases_n;i++)if(!strcmp(aliases[i].owner,terminal)){if(edge>=0||used[i])return false;edge=(int)i;}
        if(edge<0)break;
        used[edge]=true;edges++;terminal=aliases[edge].target;
    }
    if(edges!=aliases_n)return false;
    for(size_t i=0;i<ips_n;i++){if(strcmp(ips[i].owner,terminal))return false;memcpy(out->bytes[i],ips[i].bytes,16);}
    out->count=ips_n;return true;
}
