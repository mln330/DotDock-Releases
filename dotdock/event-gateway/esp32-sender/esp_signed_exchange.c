#include "esp_signed_exchange.h"
#include "pinned_peer.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "lwip/sockets.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <string.h>
static int64_t now(void *ctx){(void)ctx;return esp_timer_get_time();}
static void tick(void *ctx){(void)ctx;vTaskDelay(1);}
static int mapped(ssize_t r){
    if(r==ESP_TLS_ERR_SSL_WANT_READ||r==ESP_TLS_ERR_SSL_WANT_WRITE)return -2;
    return r>=0?(int)r:-1;
}
static int put(void *ctx,const uint8_t *p,size_t n){return mapped(esp_tls_conn_write(ctx,p,n>1024?1024:n));}
static int get(void *ctx,uint8_t *p,size_t n){return mapped(esp_tls_conn_read(ctx,p,n));}
bool dd_esp_signed_exchange(const dd_signed_request *r,const uint32_t *answers,size_t count,
                            bool non_v4_seen,bool complete,int64_t deadline,
                            dd_exchange_scratch *s,dd_exchange_result *out){
    if(!out)return false;
    *out=(dd_exchange_result){0};
    uint32_t pin;
    size_t header_len=0;
    int64_t start=esp_timer_get_time();
    if(!r||!s||!r->body||!complete||deadline<=start||deadline-start>10000000||
       !dd_select_pin(answers,count,non_v4_seen,&pin)||
       !dd_make_signed_post(s->header,sizeof s->header,&header_len,r->host,r->trusted_host,r->path,r->trusted_path,
         r->body_length,r->id,r->timestamp,r->signature,r->subscription))return false;
    struct in_addr ip={.s_addr=htonl(pin)};
    char numeric[INET_ADDRSTRLEN];
    if(!inet_ntop(AF_INET,&ip,numeric,sizeof numeric))return false;
    esp_tls_cfg_t cfg={.common_name=r->host,.skip_common_name=false,.crt_bundle_attach=esp_crt_bundle_attach,
        .addr_family=ESP_TLS_AF_INET,.non_block=true,.timeout_ms=1};
    esp_tls_t *tls=esp_tls_init();
    if(!tls)return false;
    bool ok=false;
    while(esp_timer_get_time()<deadline){
        int res=esp_tls_conn_new_async(numeric,(int)strlen(numeric),443,&cfg,tls);
        if(esp_timer_get_time()>=deadline||res<0)break;
        if(res==0){tick(NULL);continue;}
        int fd=-1;struct sockaddr_in peer={0};socklen_t len=sizeof peer;
        if(esp_tls_get_conn_sockfd(tls,&fd)!=ESP_OK||fd<0||
           getpeername(fd,(struct sockaddr *)&peer,&len)!=0||len!=sizeof peer||
           peer.sin_family!=AF_INET||peer.sin_port!=htons(443)||peer.sin_addr.s_addr!=ip.s_addr)break;
        dd_exchange_io io={.context=tls,.now_us=now,.yield_tick=tick,.write=put,.read=get};
        ok=dd_signed_exchange(r,&io,deadline,s,out);
        break;
    }
    esp_tls_conn_destroy(tls);
    if(!ok)*out=(dd_exchange_result){0};
    return ok;
}
