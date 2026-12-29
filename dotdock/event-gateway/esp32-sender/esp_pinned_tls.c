/* Prototype: outbound only. Not a webhook sender or a production authentication path yet.
 * Invoke from a bounded worker, not the UI thread. Caller establishes trusted exact hostname,
 * freshness and device pairing independently. This only opens a verified TLS connection. */
#include "pinned_peer.h"
#include "esp_tls.h"
#include "esp_crt_bundle.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <string.h>

esp_tls_t *dd_esp_open_pinned_tls(const char *host,const char *trusted_exact_host,
                                 const uint32_t *answers,size_t n,bool non_v4_seen,
                                 int timeout_ms){
    uint32_t pin;
    if(timeout_ms<1||timeout_ms>10000||!dd_callback_hostname(host,trusted_exact_host)||
       !dd_select_pin(answers,n,non_v4_seen,&pin))return NULL;
    struct in_addr ip={.s_addr=htonl(pin)};
    char numeric[INET_ADDRSTRLEN];
    if(!inet_ntop(AF_INET,&ip,numeric,sizeof(numeric)))return NULL;
    esp_tls_cfg_t cfg={0};
    cfg.common_name=host; /* SDK passes this original host independently to mbedTLS and SNI. */
    cfg.skip_common_name=false;
    cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.timeout_ms=timeout_ms;
    cfg.addr_family=ESP_TLS_AF_INET;
    esp_tls_t *tls=esp_tls_init();
    if(!tls)return NULL;
    /* Pass only the numeric address, not the original DNS name, to the connection function. */
    if(esp_tls_conn_new_sync(numeric,(int)strlen(numeric),443,&cfg,tls)!=1){esp_tls_conn_destroy(tls);return NULL;}
    /* Verify the connected peer as defense in depth before an application byte is written. */
    int fd=-1;
    struct sockaddr_in peer={0};
    socklen_t len=sizeof(peer);
    if(esp_tls_get_conn_sockfd(tls,&fd)!=ESP_OK||fd<0||getpeername(fd,(struct sockaddr *)&peer,&len)!=0||
       len!=sizeof(peer)||peer.sin_family!=AF_INET||peer.sin_port!=htons(443)||peer.sin_addr.s_addr!=ip.s_addr){
         esp_tls_conn_destroy(tls);return NULL;
    }
    return tls; /* Caller must destroy after a bounded HTTPS response; no redirects. */
}
