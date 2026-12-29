#include "http_bounds.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){unsigned x=1;uint8_t b[6145];size_t off,len;
for(unsigned k=0;k<50000;k++){
 x=x*1664525u+1013904223u;
 size_t n=x%sizeof(b);
 for(size_t i=0;i<n;i++){x=x*1664525u+1013904223u;b[i]=(uint8_t)(x>>24);}
 if(k%3==0&&n>=17)memcpy(b,"HTTP/1.1 200 OK\r\n",17);
 bool ok=dd_read_response(b,n,&off,&len);if(ok)assert(off<=n&&len<=DD_BODY_CAP&&off+len==n);else assert(!off&&!len);
}puts("PASS: 50,000 deterministic malformed-wire parser trials under UBSan");}
