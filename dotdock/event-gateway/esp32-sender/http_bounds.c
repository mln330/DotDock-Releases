#include "http_bounds.h"
#include "pinned_peer.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>
static bool path_ok(const char *p,const char *trusted){
    if(!p||!trusted)return false;
    size_t n=strnlen(p,1025),t=strnlen(trusted,1025);
    if(n<2||n>1024||n!=t||memcmp(p,trusted,n)!=0||p[0]!='/'||p[1]=='/')return false;
    for(size_t i=0;i<n;i++){unsigned char c=(unsigned char)p[i];if(c<33||c>126||c=='#'||c=='\\')return false;}
    return true;
}
bool dd_make_post(char *out,size_t cap,size_t *out_len,const char *host,const char *trusted_host,
                  const char *path,const char *trusted_path,size_t body_size){
    if(!out_len)return false;
    *out_len=0;
    if(!out||!cap||!body_size||body_size>DD_BODY_CAP||!dd_callback_hostname(host,trusted_host)||!path_ok(path,trusted_path))return false;
    int len=snprintf(out,cap,"POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",path,host,body_size);
    if(len<0||(size_t)len>=cap||(size_t)len>DD_HEADER_CAP)return false;
    *out_len=(size_t)len;return true;
}
static bool eq(const uint8_t *s,size_t n,const char *key){
    if(n!=strlen(key))return false;
    for(size_t i=0;i<n;i++)if(tolower((unsigned char)s[i])!=key[i])return false;
    return true;
}
static bool field_char(uint8_t c){
    return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||strchr("!#$%&'*+-.^_`|~",c)!=NULL;
}
static size_t line_end(const uint8_t *w,size_t start,size_t end){
    for(size_t j=start;j+1<end;j++){if(w[j]=='\r'&&w[j+1]=='\n')return j;if(w[j]<32||w[j]>126)return SIZE_MAX;}
    return SIZE_MAX;
}
bool dd_read_response(const uint8_t *w,size_t n,size_t *off,size_t *len){
    if(!off||!len)return false;
    *off=*len=0;
    if(!w||n<12||n>DD_HEADER_CAP+DD_BODY_CAP)return false;
    size_t end=n<DD_HEADER_CAP?n:DD_HEADER_CAP;
    size_t k=line_end(w,0,end);if(k==SIZE_MAX||k<12||memcmp(w,"HTTP/1.1 ",9)!=0||w[9]!='2'||w[10]<'0'||w[10]>'9'||w[11]<'0'||w[11]>'9'||(k>12&&w[12]!=' '))return false;
    unsigned code=(unsigned)(w[9]-'0')*100+(unsigned)(w[10]-'0')*10+(unsigned)(w[11]-'0');
    bool seen=false;size_t count=0;size_t body=0;
    for(size_t pos=k+2;pos<end;){
        k=line_end(w,pos,end);if(k==SIZE_MAX)return false;
        if(k==pos){body=k+2;break;}
        size_t c=pos;while(c<k&&w[c]!=':'){if(w[c]==0||!field_char(w[c]))return false;c++;}
        if(c==pos||c==k)return false;
        size_t hlen=c-pos;
        if(eq(w+pos,hlen,"transfer-encoding")||eq(w+pos,hlen,"content-encoding")||eq(w+pos,hlen,"location"))return false;
        if(eq(w+pos,hlen,"content-length")){
            if(seen)return false;
            seen=true;size_t i=c+1;while(i<k&&w[i]==' ')i++;if(i==k)return false;
            for(;i<k&&w[i]>='0'&&w[i]<='9';i++){unsigned digit=w[i]-'0';if(count>(DD_BODY_CAP-digit)/10)return false;count=count*10+digit;}
            while(i<k&&w[i]==' ')i++;
            if(i!=k||count>DD_BODY_CAP)return false;
        }
        pos=k+2;
    }
    if(!body||body>n||body>DD_HEADER_CAP)return false;
    /* 204/205 cannot carry a body. Other 2xx require an explicit bounded length.
     * Chunked, close-delimited, compressed, interim and redirect responses fail closed. */
    if(code==204||code==205){if(count||n!=body)return false;}
    else if(!seen||n-body!=count)return false;
    *off=body;*len=count;return true;
}
static bool hex_n(const char *s,size_t n){
    if(!s||strnlen(s,n+1)!=n)return false;
    for(size_t i=0;i<n;i++)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
static bool id_ok(const char *s){
    if(!s)return false;
    size_t n=strnlen(s,50);
    if(n==36&&memcmp(s,"evt_",4)==0)return hex_n(s+4,32);
    if(n==49&&memcmp(s,"msg_verification_",17)==0)return hex_n(s+17,32);
    return false;
}
static int b64(unsigned char c){
    if(c>='A'&&c<='Z')return c-'A';
    if(c>='a'&&c<='z')return c-'a'+26;
    if(c>='0'&&c<='9')return c-'0'+52;
    if(c=='+')return 62;
    if(c=='/')return 63;
    return -1;
}
static bool sig_ok(const char *s){
    if(!s||strnlen(s,48)!=47||memcmp(s,"v1,",3)!=0||s[46]!='=')return false;
    for(size_t i=3;i<46;i++)if(b64((unsigned char)s[i])<0)return false;
    return (b64((unsigned char)s[45])&3)==0;
}
bool dd_make_signed_post(char *out,size_t cap,size_t *out_len,
  const char *host,const char *trusted_host,const char *path,const char *trusted_path,
  size_t body_size,const char *id,const char *timestamp,const char *signature,const char *subscription){
    if(!out_len)return false;
    *out_len=0;
    if(!out||!cap||!body_size||body_size>DD_BODY_CAP||!dd_callback_hostname(host,trusted_host)||!path_ok(path,trusted_path))return false;
    if(!id_ok(id)||!timestamp||strnlen(timestamp,12)!=10||timestamp[0]=='0'||!sig_ok(signature)||
       !subscription||strnlen(subscription,69)!=68||memcmp(subscription,"sub_",4)!=0||!hex_n(subscription+4,64))return false;
    for(size_t i=0;i<10;i++)if(timestamp[i]<'0'||timestamp[i]>'9')return false;
    int len=snprintf(out,cap,"POST %s HTTP/1.1\r\nHost: %s\r\nContent-Type: application/json\r\nContent-Length: %zu\r\nwebhook-id: %s\r\nwebhook-timestamp: %s\r\nwebhook-signature: %s\r\nX-MCP-Subscription-Id: %s\r\nConnection: close\r\n\r\n",path,host,body_size,id,timestamp,signature,subscription);
    if(len<0||(size_t)len>=cap||(size_t)len>DD_HEADER_CAP)return false;
    *out_len=(size_t)len;return true;
}
