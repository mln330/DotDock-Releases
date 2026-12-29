/* Link-only commissioning proof; never flash. All values synthetic and invalid. */
#include "esp_tls.h"
#include "pinned_peer.h"
#include "http_bounds.h"
#include "esp_signed_exchange.h"
#include "esp_dns_resolve.h"
#include "esp_timer.h"
#include <stdio.h>
extern esp_tls_t *dd_esp_open_pinned_tls(const char *,const char *,const uint32_t *,size_t,bool,int);
static volatile unsigned gate;
static dd_exchange_scratch scratch;
void app_main(void){
    size_t n=0;char out[512];
    uint32_t blocked=gate; /* zero by default; code never initiates a socket in this test */
    if(gate) return; 
    esp_tls_t *tls=dd_esp_open_pinned_tls("callback.example.com","not-the-trusted-host.example.com",&blocked,1,false,500);
    if(tls) esp_tls_conn_destroy(tls);
    bool yes=dd_make_signed_post(out,sizeof(out),&n,"callback.example.com","other.example.com","/x","/x",1,"bad","0","bad","bad");
    size_t off=0,len=0; const uint8_t response[]="HTTP/1.1 204 No Content\r\n\r\n";
    bool parsed=dd_read_response(response,sizeof(response)-1,&off,&len);
    dd_signed_request request={.host="callback.example.com",.trusted_host="other.example.com"};
    dd_exchange_result result;
    bool sent=dd_esp_signed_exchange(&request,&blocked,1,false,false,esp_timer_get_time()+500000,&scratch,&result);
    bool resolved=dd_esp_resolve_exchange(NULL,&request,esp_timer_get_time()+500000,&scratch,&result);
    printf("Native DNS exchange (must refuse): %d\n",resolved);
    printf("Native signed exchange (must refuse): %d\n",sent);
    printf("Link-only fixture: %d %u %d %u\n",yes,(unsigned)n,parsed,(unsigned)len);
}
