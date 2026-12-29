#include "http_bounds.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
    const char *host="callback.example.com",*path="/exact/challenge?opaque=1";char buf[2048];size_t n;
    assert(dd_make_post(buf,sizeof(buf),&n,host,host,path,path,25));
    assert(n==strlen(buf)&&strstr(buf,"Host: callback.example.com\r\n")&&strstr(buf,"Content-Length: 25\r\n"));
    assert(!dd_make_post(buf,5,&n,host,host,path,path,25)&&n==0);
    assert(!dd_make_post(buf,sizeof(buf),&n,"evil.example.com",host,path,path,25));
    assert(!dd_make_post(buf,sizeof(buf),&n,host,host,"/different",path,25));
    assert(!dd_make_post(buf,sizeof(buf),&n,host,host,"//example.com","//example.com",25));
    assert(!dd_make_post(buf,sizeof(buf),&n,host,host,"/a\r\nb","/a\r\nb",25));
    assert(!dd_make_post(buf,sizeof(buf),&n,host,host,path,path,DD_BODY_CAP+1));
    const char *ok[]={"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}","HTTP/1.1 204 No Content\r\n\r\n","HTTP/1.1 202 Accepted\r\ncOnTeNt-LeNgTh: 0\r\n\r\n"};
    const char *bad[]={"HTTP/1.1 302 Found\r\nLocation: /evil\r\nContent-Length: 0\r\n\r\n","HTTP/1.1 400 Bad\r\nContent-Length: 0\r\n\r\n","HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n{}","HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\n{}","HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\n{}","HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n","HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 0\r\n\r\n","HTTP/1.1 200 OK\r\nContent-Length: 99999999999999\r\n\r\n","HTTP/1.1 200 OK\r\nContent-Length: -1\r\n\r\n","HTTP/1.1 200 OK\r\n Content-Length: 0\r\n\r\n","HTTP/1.1 200 OK\r\n\r\n","HTTP/1.1 204 No Content\r\nContent-Length: 1\r\n\r\nX","HTTP/1.1 204 No Content\r\n\r\nX","HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n","HTTP/1.1 200 OK\nContent-Length: 0\n\n","HTTP/1.1 200 OK\r\nContent-Length: 0\r\n","HTTP/1.1 200 OK\r\nContent-Length: 0extra\r\n\r\n"};
    size_t o,l;
    for(size_t i=0;i<sizeof(ok)/sizeof(*ok);i++){assert(dd_read_response((const uint8_t*)ok[i],strlen(ok[i]),&o,&l));assert(o+l==strlen(ok[i]));}
    for(size_t i=0;i<sizeof(bad)/sizeof(*bad);i++){assert(!dd_read_response((const uint8_t*)bad[i],strlen(bad[i]),&o,&l));assert(o==0&&l==0);}
    // Exhaustively truncate one valid response; no partial read can be accepted.
    for(size_t i=0;i<strlen(ok[0]);i++)assert(!dd_read_response((const uint8_t*)ok[0],i,&o,&l));
    puts("PASS: 7 request cases, 3 accepted and 17 rejected response cases, all truncations refused; no network");
}
