#include "dns_packet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define HOST "connectors.api.openai.com"
static size_t base(uint8_t *p,uint16_t type,unsigned n){
    size_t len=0;assert(dd_dns_query(p,512,&len,0x1234,HOST,type));p[2]=0x81;p[3]=0x80;p[7]=(uint8_t)n;return len;
}
static size_t rr(uint8_t*p,size_t at,uint16_t type,const uint8_t *b,size_t n){
    const uint8_t fixed[]={0xc0,0x0c,0,(uint8_t)type,0,1,0,0,0,60,0,(uint8_t)n};
    memcpy(p+at,fixed,sizeof fixed);memcpy(p+at+sizeof fixed,b,n);return at+sizeof fixed+n;
}
int main(void){
    uint8_t b[512],good[512];dd_dns_answers out;
    const uint8_t a[]={172,64,149,72},a2[]={104,18,38,184},bad[]={192,168,0,1};
    const uint8_t v6[]={0x2a,6,0x98,0xc1,0x3b,0x10,0,0,0,0,0,0,0xac,0x40,0x95,0x48};
    size_t n=base(good,1,2);n=rr(good,n,1,a,4);n=rr(good,n,1,a2,4);
    assert(dd_dns_parse(good,n,0x1234,HOST,1,&out)&&out.count==2&&!memcmp(out.bytes[1],a2,4));
    for(size_t i=0;i<n;i++)assert(!dd_dns_parse(good,i,0x1234,HOST,1,&out));
    memcpy(b,good,n);b[2]|=2;assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    memcpy(b,good,n);b[1]^=1;assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    memcpy(b,good,n);b[3]|=3;assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    memcpy(b,good,n);b[n]=0;assert(!dd_dns_parse(b,n+1,0x1234,HOST,1,&out));
    memcpy(b,good,n);memcpy(b+n-4,bad,4);assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    assert(!dd_dns_parse(good,n,0x1234,HOST,28,&out));
    n=base(b,28,1);n=rr(b,n,28,v6,16);assert(dd_dns_parse(b,n,0x1234,HOST,28,&out)&&out.count==1);
    const uint8_t rejects[][16]={{0},{0xfc},{0xfe,0x80},{0x20,1,0xd,0xb8},{0x20,2},{0x3f,0xff},{0x20,1,0,1},{0xff}};
    for(size_t i=0;i<sizeof rejects/sizeof rejects[0];i++){assert(!dd_dns_public_v6(rejects[i]));memcpy(b+n-16,rejects[i],16);assert(!dd_dns_parse(b,n,0x1234,HOST,28,&out));}
    // CNAME answer followed by terminal A using a pointer into the alias RDATA.
    const uint8_t alias[]={4,'e','d','g','e',7,'e','x','a','m','p','l','e',3,'c','o','m',0};
    n=base(b,1,2);size_t target=n+12;n=rr(b,n,5,alias,sizeof alias);
    size_t last=n;n=rr(b,n,1,a,4);b[last]=(uint8_t)(0xc0|(target>>8));b[last+1]=(uint8_t)target;
    assert(dd_dns_parse(b,n,0x1234,HOST,1,&out)&&out.count==1);
    b[last]=0xc0;b[last+1]=0x0c;assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    // A forward-pointing compression pointer and nonmatching address owner must refuse.
    b[last+1]=(uint8_t)(last+2);assert(!dd_dns_parse(b,n,0x1234,HOST,1,&out));
    printf("DNS bounded packet/mixed private/truncation fixtures PASS\n");
}
