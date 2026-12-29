#include "pinned_peer.h"
#include <assert.h>
#include <stdio.h>
#define V4(a,b,c,d) (((uint32_t)(a)<<24)|((uint32_t)(b)<<16)|((uint32_t)(c)<<8)|(uint32_t)(d))
int main(void){
  const uint32_t blocked[]={0,V4(10,9,8,7),V4(100,64,0,0),V4(100,127,255,255),V4(127,1,2,3),V4(168,63,129,16),V4(169,254,169,254),V4(172,16,1,2),V4(172,31,255,255),V4(192,0,0,9),V4(192,0,2,3),V4(192,88,99,1),V4(192,168,0,1),V4(198,18,0,1),V4(198,19,255,255),V4(198,51,100,1),V4(203,0,113,1),V4(224,0,0,1),V4(239,255,255,255),V4(240,0,0,0),UINT32_MAX};
  for(size_t i=0;i<sizeof(blocked)/sizeof(blocked[0]);++i)assert(!dd_public_ipv4(blocked[i]));
  const uint32_t public_answers[]={V4(1,1,1,1),V4(8,8,8,8),V4(172,32,1,1)};uint32_t pin=0;
  assert(dd_select_pin(public_answers,3,false,&pin)&&pin==public_answers[0]);
  assert(!dd_select_pin(public_answers,3,true,&pin)&&pin==0);
  assert(!dd_select_pin(public_answers,0,false,&pin)&&pin==0);
  assert(!dd_select_pin(public_answers,9,false,&pin));
  uint32_t mixed[]={public_answers[0],blocked[1]};assert(!dd_select_pin(mixed,2,false,&pin)&&pin==0);
  assert(!dd_select_pin(NULL,1,false,&pin));assert(!dd_select_pin(public_answers,3,false,NULL));
  const char *host="callback.example.com";assert(dd_callback_hostname(host,host));
  const char *bad[]={"callback.example.com.evil.com","CALLBACK.example.com","127.0.0.1","callback.example.com.","callback.example.com:443","https://callback.example.com","callback.example.com@evil.com","a..com","a.-bad.com","a.bad-.com","a.123","a.b/c","a.b\r\n"};
  for(size_t i=0;i<sizeof(bad)/sizeof(bad[0]);++i){assert(!dd_callback_hostname(bad[i],host));if(i>0)assert(!dd_callback_hostname(bad[i],bad[i]));}
  assert(!dd_callback_hostname(NULL,host));assert(!dd_callback_hostname(host,NULL));
  puts("PASS: 21 blocked addresses, exact pin, mixed/empty/IPv6 refusal, 13 invalid/foreign host cases, no network");return 0;
}
