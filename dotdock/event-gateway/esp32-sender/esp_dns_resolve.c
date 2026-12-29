#include "esp_dns_resolve.h"
#include "dns_packet.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "lwip/sockets.h"
#include <errno.h>
#include <string.h>
#include <unistd.h>
static bool wait_fd(int fd,bool writing,int64_t deadline){
    for(;;){
        int64_t left=deadline-esp_timer_get_time();
        if(left<=0)return false;
        fd_set fds;FD_ZERO(&fds);FD_SET(fd,&fds);
        struct timeval tv={.tv_sec=(long)(left/1000000),.tv_usec=(long)(left%1000000)};
        int ret=select(fd+1,writing?NULL:&fds,writing?&fds:NULL,NULL,&tv);
        if(ret>0)return esp_timer_get_time()<deadline;
        if(ret<0&&errno==EINTR)continue;
        return false;
    }
}
static bool query(const esp_netif_ip_info_t *local,const esp_netif_dns_info_t *resolver,
                  const char *host,uint16_t type,int64_t deadline,dd_dns_answers *out){
    uint8_t bytes[DD_DNS_WIRE_CAP+1];size_t size=0;
    uint16_t id=(uint16_t)esp_random();
    if(!dd_dns_query(bytes,DD_DNS_WIRE_CAP,&size,id,host,type)||esp_timer_get_time()>=deadline)return false;
    int fd=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);
    if(fd<0)return false;
    struct sockaddr_in src={.sin_family=AF_INET,.sin_addr.s_addr=local->ip.addr};
    struct sockaddr_in dst={.sin_family=AF_INET,.sin_port=htons(53),.sin_addr.s_addr=resolver->ip.u_addr.ip4.addr};
    bool ok=false;
    int nonblock=1;
    if(ioctl(fd,FIONBIO,&nonblock)==0&&bind(fd,(struct sockaddr *)&src,sizeof src)==0&&
       connect(fd,(struct sockaddr *)&dst,sizeof dst)==0&&wait_fd(fd,true,deadline)){
        if(send(fd,bytes,size,0)==(ssize_t)size&&wait_fd(fd,false,deadline)){
            ssize_t received=recv(fd,bytes,sizeof bytes,0);
            if(received>0&&esp_timer_get_time()<deadline)
                ok=dd_dns_parse(bytes,(size_t)received,id,host,type,out);
        }
    }
    close(fd);
    return ok;
}
bool dd_esp_resolve_exchange(esp_netif_t *station,const dd_signed_request *request,
                             int64_t deadline,dd_exchange_scratch *scratch,
                             dd_exchange_result *out){
    if(!out)return false;
    *out=(dd_exchange_result){0};
    int64_t now=esp_timer_get_time();
    if(!station||!request||!scratch||deadline<=now||deadline-now>10000000||
       !dd_callback_hostname(request->host,request->trusted_host)||!esp_netif_is_netif_up(station))return false;
    esp_netif_ip_info_t local={0};esp_netif_dns_info_t resolver={0};
    if(esp_netif_get_ip_info(station,&local)!=ESP_OK||!local.ip.addr||
       esp_netif_get_dns_info(station,ESP_NETIF_DNS_MAIN,&resolver)!=ESP_OK||
       resolver.ip.type!=ESP_IPADDR_TYPE_V4||!resolver.ip.u_addr.ip4.addr)return false;
    dd_dns_answers a={0},aaaa={0};
    if(!query(&local,&resolver,request->host,1,deadline,&a)||
       !query(&local,&resolver,request->host,28,deadline,&aaaa))return false;
    uint32_t pins[DD_DNS_ANSWERS];
    for(size_t i=0;i<a.count;i++){const uint8_t*b=a.bytes[i];pins[i]=((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];}
    /* Both families were completely validated, but only connect to an exact IPv4 pin. */
    return dd_esp_signed_exchange(request,pins,a.count,false,true,deadline,scratch,out);
}
