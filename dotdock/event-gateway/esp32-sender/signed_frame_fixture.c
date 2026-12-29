#include "http_bounds.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 const char *host="callback.example.com",*path="/opaque/challenge";
 const char *id="msg_verification_0123456789abcdef0123456789abcdef",*ts="1798064000";
 const char *sig="v1,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=";
 const char *sub="sub_0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
 char b[2048];size_t n;
 #define FRAME(I,T,S,U) dd_make_signed_post(b,sizeof(b),&n,host,host,path,path,83,I,T,S,U)
 assert(FRAME(id,ts,sig,sub));assert(strstr(b,"webhook-id: msg_verification_"));assert(strstr(b,"webhook-timestamp: 1798064000\r\n"));assert(strstr(b,"X-MCP-Subscription-Id: sub_"));assert(n==strlen(b));
 assert(FRAME("evt_0123456789abcdef0123456789abcdef",ts,sig,sub));
 assert(!FRAME("a\r\nHost: evil",ts,sig,sub));assert(!FRAME(id,"17980\r\n000",sig,sub));
 assert(!FRAME(id,"0179806400",sig,sub));assert(!FRAME(id,ts,"v1,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAB=",sub));
 assert(!FRAME(id,ts,"v1,AAAA\r\nAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=",sub));assert(!FRAME(id,ts,sig,"sub_evil"));
 assert(!FRAME(id,ts,sig,NULL));assert(!FRAME(NULL,ts,sig,sub));assert(!FRAME(id,NULL,sig,sub));assert(!FRAME(id,ts,NULL,sub));
 assert(!dd_make_signed_post(b,12,&n,host,host,path,path,83,id,ts,sig,sub)&&n==0);
 puts("PASS: 2 signed envelope shapes and 11 malformed/truncated requests rejected (synthetic signature only)");
}
