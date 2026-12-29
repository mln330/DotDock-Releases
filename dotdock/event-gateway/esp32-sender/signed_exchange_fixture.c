#include "signed_exchange.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    const char *response;size_t pos,received;
    uint8_t sent[DD_HEADER_CAP+DD_BODY_CAP];size_t sent_len;
    int64_t clock;int stall;bool fail_write;size_t fragment;
} fake;
static int64_t now(void *p){return ((fake *)p)->clock;}
static void tick(void *p){((fake *)p)->clock+=100;}
static int put(void *p,const uint8_t *data,size_t n){
    fake *f=p;f->clock+=10;
    if(f->fail_write)return -1;
    if(f->stall==1)return -2;
    if(n>7)n=7;
    assert(f->sent_len+n<=sizeof f->sent);
    memcpy(f->sent+f->sent_len,data,n);f->sent_len+=n;return n;
}
static int get(void *p,uint8_t *data,size_t n){
    fake *f=p;f->clock+=10;
    if(f->stall==2)return -2;
    size_t left=strlen(f->response)-f->pos;
    if(n>left)n=left;
    if(n>f->fragment)n=f->fragment;
    memcpy(data,f->response+f->pos,n);f->pos+=n;f->received++;return n;
}
static const dd_signed_request r={
 .host="example.com",.trusted_host="example.com",.path="/callback",.trusted_path="/callback",
 .id="evt_0123456789abcdef0123456789abcdef",.timestamp="1798060000",
 .signature="v1,AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=",
 .subscription="sub_0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef",
 .body=(const uint8_t *)"{}",.body_length=2
};
static dd_exchange_scratch scratch;
static bool run(fake *f,int64_t deadline,dd_exchange_result *result){
    dd_exchange_io io={.context=f,.now_us=now,.yield_tick=tick,.write=put,.read=get};
    return dd_signed_exchange(&r,&io,deadline,&scratch,result);
}
int main(void){
    const char *valid="HTTP/1.1 200 OK\r\nContent-Type: application/json; charset=UTF-8\r\nContent-Length: 2\r\n\r\n{}";
    dd_exchange_result result;
    for(size_t fragment=1;fragment<=64;fragment++){
        fake f={.response=valid,.fragment=fragment};
        assert(run(&f,100000,&result)&&result.status==200&&result.json&&result.body_length==2);
        assert(memcmp(scratch.response+result.body_offset,"{}",2)==0);
        assert(f.sent_len>=2&&memcmp(f.sent+f.sent_len-2,"{}",2)==0);
        char expected[DD_HEADER_CAP+1];size_t length;
        assert(dd_make_signed_post(expected,sizeof expected,&length,r.host,r.trusted_host,r.path,r.trusted_path,2,r.id,r.timestamp,r.signature,r.subscription));
        assert(f.sent_len==length+2&&memcmp(f.sent,expected,length)==0);
    }
    fake a={.response="HTTP/1.1 204 No Content\r\n\r\n",.fragment=9};
    assert(run(&a,100000,&result)&&result.status==204&&!result.json&&!result.body_length);
    fake b={.response="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Type: text/plain\r\n\r\n{}",.fragment=99};
    assert(run(&b,100000,&result)&&!result.json);
    const char *bad[]={
      "HTTP/1.1 302 Redirect\r\nContent-Length: 0\r\n\r\n",
      "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Type: application/json\r\nContent-Type: text/plain\r\n\r\n{}",
      "HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n{}",
      "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\n{}\r\n0\r\n\r\n",
      "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}extra"
    };
    for(size_t i=0;i<sizeof bad/sizeof bad[0];i++){
        fake f={.response=bad[i],.fragment=4096};
        assert(!run(&f,100000,&result)&&!result.status);
    }
    for(int stall=1;stall<=2;stall++){
        fake f={.response=valid,.fragment=1,.stall=stall};
        assert(!run(&f,1000,&result)&&!result.status&&f.clock>=1000&&f.clock<1110);
    }
    fake expired={.response=valid,.fragment=1,.clock=50};
    assert(!run(&expired,50,&result)&&expired.sent_len==0&&expired.received==0);
    fake broken={.response=valid,.fragment=3,.fail_write=true};
    assert(!run(&broken,100000,&result)&&broken.received==0);
    puts("Signed exchange: exact bytes, 64 fragmentation patterns, status/type, malformed and deadline cases PASS");
}
