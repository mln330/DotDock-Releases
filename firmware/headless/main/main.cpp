// Config-selected virtual hardware display for DotDock. Native LVGL pixels,
// no browser-side renderer or real account data. One local WPA2 test client.
#include "wisp/shell/dotdock_home.hpp"
#include "private-frame-gate.hpp"
#include "wisp/os/os.hpp"
#include "wisp/ui/fonts.hpp"
#include "theme_internal.hpp"
#include "esp_timer.h"
#include "esp_random.h"
#include "bootloader_random.h"
#include "esp_wifi.h"
#include "esp_netif.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_heap_caps.h"
#include "nvs_flash.h"
#include "lwip/sockets.h"
#include "ap_address.hpp"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <memory>
#include <array>
#include <algorithm>
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
#include "usb_bench.hpp"
#include "wisp/shell/dotdock_scene.hpp"
#include "wisp/base/json.hpp"
#include "psa/crypto.h"
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
#include "native-psa.hpp"
#include "native-client.hpp"
#include "qa-vector.hpp"
#include "native-pairing.hpp"
#include "native-pairing-client.hpp"
#include "native-pairing-vector.hpp"
#include "durable/native-esp-adapter.hpp" // compiled, not activated on public bench
#if CONFIG_IDF_TARGET_ESP32S3
#include "durable/native-runtime.hpp"
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
#include "public-test-link-store.hpp"
#include "wisp/shell/dotdock_pair_code.hpp"
#include "esp_netif_sntp.h"
#include "freertos/queue.h"
#include <sys/time.h>
#endif
#endif
#endif
#include <atomic>
#endif
namespace wisp::os { uint64_t now_ms(){return esp_timer_get_time()/1000;} }
namespace wisp::ui { const lv_font_t* default_font(){return &lv_font_montserrat_16;} }
namespace {
constexpr int Width=320,Height=480,Rows=12;
alignas(16) static uint16_t tile[Width*Rows];
static lv_display_t* display=nullptr;
static lv_indev_t* touch=nullptr;
static std::unique_ptr<wisp::shell::DotDockHome> home;
static lv_obj_t* root=nullptr;
static int px=0,py=0; static bool pressed=false;
static int64_t last_touch_us=0;
static httpd_req_t* frame_request=nullptr;
static PrivateFrameGate private_frame_gate; // not armed in the public bench
#if defined(DOTDOCK_HEADLESS_MAILBOX_QA) && CONFIG_IDF_TARGET_ESP32S3
static ddprod::EspFrameSession* private_capture=nullptr;
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
static ddprod::EspFrameSession* mirror_capture=nullptr;
#endif
#endif
static bool frame_ok=false;
static size_t frame_pixels=0;
static uint64_t frame_transport_us=0;
static bool measure_touch=false;static size_t touch_pixels=0,touch_bands=0;
static char token[33]{};
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
static char lan_token[33]{};
static esp_netif_t* sta_netif=nullptr;
static std::atomic<bool> station_ready{false};
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
static std::atomic<bool> persist_station_after_dhcp{false},station_profile_configured{false};
static std::string durable_offer_url;
#endif
#endif
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
// Capture only inside the HTTP server task. Exact coverage, not physical-panel proof.
static std::array<uint8_t,(Width*Height+7)/8> usb_coverage{};
static bool usb_capture=false,usb_capture_ok=false;
static size_t usb_pixels=0;
static httpd_handle_t usb_server=nullptr;
static std::string usb_current_id;
#endif
extern const unsigned char screen_html_start[] asm("_binary_screen_html_start");
extern const unsigned char screen_html_end[] asm("_binary_screen_html_end");

static uint32_t ticks(){return static_cast<uint32_t>(wisp::os::now_ms());}
static void read_touch(lv_indev_t*,lv_indev_data_t* d){
    d->point.x=px;d->point.y=py;d->state=pressed?LV_INDEV_STATE_PRESSED:LV_INDEV_STATE_RELEASED;
}
static void encode16(unsigned char* p,unsigned v){p[0]=v&255;p[1]=(v>>8)&255;}
static void flush(lv_display_t* d,const lv_area_t* a,uint8_t* buf){
    const int w=a->x2-a->x1+1,h=a->y2-a->y1+1;
    if(measure_touch&&w>0&&h>0){touch_pixels+=static_cast<size_t>(w)*h;++touch_bands;}
    if(frame_request&&frame_ok&&private_frame_gate.publicPixels()){
        if(a->x1<0||a->y1<0||a->x2>=Width||a->y2>=Height||w<=0||h<=0||
           static_cast<size_t>(w)*h>Width*Rows){frame_ok=false;}
        else{
            unsigned char header[8];
            encode16(header,a->x1);encode16(header+2,a->y1);encode16(header+4,w);encode16(header+6,h);
            const size_t n=static_cast<size_t>(w)*h;
            const auto net_start=esp_timer_get_time();frame_ok=httpd_resp_send_chunk(frame_request,reinterpret_cast<const char*>(header),sizeof header)==ESP_OK&&
                httpd_resp_send_chunk(frame_request,reinterpret_cast<const char*>(buf),n*2)==ESP_OK;frame_transport_us+=esp_timer_get_time()-net_start;
            if(frame_ok)frame_pixels+=n;
        }
    }
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
    if(usb_capture&&usb_capture_ok){
        if(a->x1<0||a->y1<0||a->x2>=Width||a->y2>=Height||w<=0||h<=0||static_cast<size_t>(w)*h>Width*Rows)usb_capture_ok=false;
        else for(int y=a->y1;y<=a->y2;y++)for(int x=a->x1;x<=a->x2;x++){
            size_t i=static_cast<size_t>(y)*Width+x;const uint8_t mask=uint8_t(1u<<(i%8));
            if(usb_coverage[i/8]&mask)usb_capture_ok=false;
            else{usb_coverage[i/8]|=mask;++usb_pixels;}
        }
    }
#endif
#if defined(DOTDOCK_HEADLESS_MAILBOX_QA) && CONFIG_IDF_TARGET_ESP32S3
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    if(private_frame_gate.publicPixels()&&mirror_capture){
        if(w<=0||h<=0||w>Width||h>Rows||!mirror_capture->band(a->x1,a->y1,w,h,std::span<const uint8_t>(buf,size_t(w)*h*2))){printf("DD mirror band rejected x=%d y=%d w=%d h=%d\n",int(a->x1),int(a->y1),w,h);mirror_capture->abort();mirror_capture=nullptr;}
    }
#endif
    if(private_frame_gate.privateMode()&&private_capture){
        if(w<=0||h<=0||w>Width||h>Rows||!private_capture->band(a->x1,a->y1,w,h,std::span<const uint8_t>(buf,size_t(w)*h*2))){private_capture->abort();private_capture=nullptr;}
    }
#endif
    lv_display_flush_ready(d);
}
static bool exact_header(httpd_req_t* r,const char* field,const char* expected){
    char val[80];return httpd_req_get_hdr_value_str(r,field,val,sizeof val)==ESP_OK&&strcmp(val,expected)==0;
}
static bool ap_socket(httpd_req_t* r){
    sockaddr_storage local{};socklen_t length=sizeof local;
    const int fd=httpd_req_to_sockfd(r);
    if(fd<0||getsockname(fd,reinterpret_cast<struct sockaddr*>(&local),&length)!=0||
        !dotdock_ap_local_address(local,length)||!exact_header(r,"Host","192.168.4.1"))return false;
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    sockaddr_storage peer{};socklen_t pn=sizeof peer;
    if(getpeername(fd,reinterpret_cast<sockaddr*>(&peer),&pn)!=0)return false;
    const auto ip=dotdock_socket_ipv4(peer,pn);
    if((ip&0xffffff00u)!=0xc0a80400u||(ip&255u)<2u||(ip&255u)==255u)return false;
#endif
    return true;
}
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
static uint32_t host_ipv4(const esp_ip4_addr_t& ip) { return ntohl(ip.addr); }
static bool station_info(esp_netif_ip_info_t& ip) {
    return station_ready.load() && sta_netif && esp_netif_get_ip_info(sta_netif,&ip)==ESP_OK;
}
static bool lan_socket(httpd_req_t* r,char* host,size_t host_size) {
    esp_netif_ip_info_t ip{}; if(!station_info(ip))return false;
    sockaddr_storage local{},peer{};socklen_t ln=sizeof local,pn=sizeof peer;
    int fd=httpd_req_to_sockfd(r);
    if(fd<0||getsockname(fd,reinterpret_cast<sockaddr*>(&local),&ln)!=0||
       getpeername(fd,reinterpret_cast<sockaddr*>(&peer),&pn)!=0||
       !dotdock_lan_peer(host_ipv4(ip.ip),host_ipv4(ip.netmask),dotdock_socket_ipv4(local,ln),dotdock_socket_ipv4(peer,pn))) return false;
    snprintf(host,host_size,IPSTR,IP2STR(&ip.ip));
    return exact_header(r,"Host",host);
}
#endif
static bool authorized(httpd_req_t* r){
    if(ap_socket(r))return exact_header(r,"X-DotDock-Bench",token);
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    char host[16];return lan_socket(r,host,sizeof host)&&exact_header(r,"X-DotDock-Bench",lan_token);
#else
    return false;
#endif
}
static bool viewer_origin(httpd_req_t* r){
    if(ap_socket(r))return exact_header(r,"Origin","http://192.168.4.1");
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    char host[16],origin[24];
    if(!lan_socket(r,host,sizeof host))return false;
    snprintf(origin,sizeof origin,"http://%s",host);return exact_header(r,"Origin",origin);
#else
    return false;
#endif
}
static esp_err_t forbid(httpd_req_t* r){httpd_resp_set_status(r,"403 Forbidden");return httpd_resp_sendstr(r,"Denied");}
static void headers(httpd_req_t* r){httpd_resp_set_hdr(r,"Cache-Control","no-store");httpd_resp_set_hdr(r,"X-Content-Type-Options","nosniff");httpd_resp_set_hdr(r,"X-Frame-Options","DENY");httpd_resp_set_hdr(r,"Referrer-Policy","no-referrer");}
static esp_err_t page(httpd_req_t* r){
    const bool ap=ap_socket(r);
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    char host[16];if(!ap&&!lan_socket(r,host,sizeof host))return forbid(r);
#else
    if(!ap)return forbid(r);
#endif
    headers(r);httpd_resp_set_type(r,"text/html; charset=utf-8");
    httpd_resp_set_hdr(r,"Content-Security-Policy","default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'");
    std::string html(reinterpret_cast<const char*>(screen_html_start),screen_html_end-screen_html_start);
    auto pos=html.find("__TOKEN__");if(pos==std::string::npos)return ESP_FAIL;html.replace(pos,9,ap?token:"");
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    if(!ap){
        // LAN token is supplied by the owner via URL fragment, never in response HTML.
        if(auto at=html.find("const token=''");at!=std::string::npos)html.replace(at,14,"const token=location.hash.slice(1)");
    }else if(auto at=html.find("id=\"wifi-setup\" hidden");at!=std::string::npos){
        html.replace(at,strlen("id=\"wifi-setup\" hidden"),"id=\"wifi-setup\"");
    }
#endif
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
    const std::string old="Bench mode. Voice and live account data remain disabled until secure pairing is verified.";
    if(auto at=html.find(old);at!=std::string::npos)html.replace(at,old.size(),"USB bridge bench: receiving public test views over physical USB only. No account data or live voice. LAN viewer is public-test-only when enabled.");
    if(auto at=html.find("<details>");at!=std::string::npos)html.replace(at,9,"<details hidden>");
#endif
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    auto replace_once=[&](std::string_view a,std::string_view b){if(auto i=html.find(a);i!=std::string::npos)html.replace(i,a.size(),b);};
    replace_once("USB bridge bench: receiving public test views over physical USB only. No account data or live voice. LAN viewer is public-test-only when enabled.","Public-information voice device. Link once to NOVA; no account dashboard over this local viewer.");
    replace_once("Home Wi-Fi (temporary)","Home Wi-Fi (saved)");
    replace_once("The password stays on this device until reset.","The password is saved on this device after a successful connection.");
    replace_once("id=\"open-pairing\" hidden","id=\"open-pairing\"");
#endif
    return httpd_resp_send(r,html.data(),html.size());
}
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
static esp_err_t pairing_public_handler(httpd_req_t* r){
    if(!authorized(r)||!private_frame_gate.publicPixels())return forbid(r);
    headers(r);httpd_resp_set_type(r,"text/plain; charset=utf-8");
    if(durable_offer_url.empty()){httpd_resp_set_status(r,"404 Not Found");return httpd_resp_sendstr(r,"Start Link your Dot on the native screen first.");}
    return httpd_resp_send(r,durable_offer_url.data(),durable_offer_url.size());
}
#endif
static esp_err_t frame(httpd_req_t* r){
    if(!private_frame_gate.publicPixels()||!authorized(r))return forbid(r);
    const auto start=esp_timer_get_time();
    // All LVGL access runs in the single HTTP server task; no panel framebuffer.
    if(pressed&&esp_timer_get_time()-last_touch_us>2000000){pressed=false;lv_indev_read(touch);}
    home->refresh();lv_timer_handler();
    headers(r);httpd_resp_set_type(r,"application/octet-stream");
    frame_request=r;frame_pixels=0;frame_transport_us=0;frame_ok=true;lv_obj_invalidate(root);lv_refr_now(display);frame_request=nullptr;
    if(!frame_ok||frame_pixels!=Width*Height){printf("DD frame failed pixels=%u\n",(unsigned)frame_pixels);return ESP_FAIL;}
    auto ret=httpd_resp_send_chunk(r,nullptr,0);
    printf("DD frame stages us total=%lld network=%llu native_plus_overhead=%lld\n",(long long)(esp_timer_get_time()-start),(unsigned long long)frame_transport_us,(long long)(esp_timer_get_time()-start-frame_transport_us));
    printf("DD frame ms=%lld heap=%u min_heap=%u largest=%u\n",(esp_timer_get_time()-start)/1000,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    return ret;
}
static esp_err_t touch_handler(httpd_req_t* r){
    if(!private_frame_gate.publicPixels()||!authorized(r)||!viewer_origin(r)||
       !exact_header(r,"Content-Type","application/octet-stream")||r->content_len!=5)return forbid(r);
    unsigned char b[5];size_t received=0;
    while(received<sizeof b){int n=httpd_req_recv(r,reinterpret_cast<char*>(b+received),sizeof b-received);if(n<=0)return ESP_FAIL;received+=n;}
    const int x=b[0]|(b[1]<<8),y=b[2]|(b[3]<<8);
    if(x>=Width||y>=Height||b[4]>1)return forbid(r);
    px=x;py=y;pressed=b[4]!=0;last_touch_us=esp_timer_get_time();
    measure_touch=true;touch_pixels=0;touch_bands=0;
    const auto started=esp_timer_get_time();lv_indev_read(touch);const auto a=esp_timer_get_time();
    home->refresh();const auto btime=esp_timer_get_time();lv_timer_handler();const auto c=esp_timer_get_time();
    lv_refr_now(display);const auto end=esp_timer_get_time();measure_touch=false;
    char perf[140];std::snprintf(perf,sizeof perf,"%lld,%lld,%lld,%lld,%lld,%u,%u",(long long)(end-started),(long long)(a-started),(long long)(btime-a),(long long)(c-btime),(long long)(end-c),(unsigned)touch_pixels,(unsigned)touch_bands);
    httpd_resp_set_hdr(r,"X-DD-Native-Touch-Perf",perf);
    printf("DD native touch perf %d %s\n",int(pressed),perf);
    // Voice intentionally disabled until the same authenticated device request transport is wired.
    headers(r);return httpd_resp_sendstr(r,"ok");
}
static esp_err_t view_handler(httpd_req_t* r){
    if(!private_frame_gate.publicPixels())return forbid(r);
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
    // USB is the only ViewSpec injection channel in this build.
    return forbid(r);
#else
    if(!authorized(r)||!exact_header(r,"Origin","http://192.168.4.1")||
       !exact_header(r,"Content-Type","application/json"))return forbid(r);
    if(r->content_len<1||r->content_len>6144){httpd_resp_set_status(r,"413 Content Too Large");return httpd_resp_sendstr(r,"View too large");}
    // Benchmark only, local AP and CSRF-bound. No external actions or model call.
    std::string value(static_cast<size_t>(r->content_len),'\0');size_t received=0;
    while(received<value.size()){int n=httpd_req_recv(r,value.data()+received,value.size()-received);if(n<=0)return ESP_FAIL;received+=n;}
    if(value.find('\0')!=std::string::npos)return forbid(r);
    const auto started=esp_timer_get_time();auto accepted=home->show_view(value);
    std::fill(value.begin(),value.end(),'\0');
    home->refresh();lv_refr_now(display);
    printf("DD local ViewSpec valid=%d ms=%lld heap=%u min_heap=%u largest=%u\n",bool(accepted),(esp_timer_get_time()-started)/1000,
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),
        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    headers(r);
    if(!accepted){httpd_resp_set_status(r,"400 Bad Request");return httpd_resp_sendstr(r,"Invalid declarative view");}
    return httpd_resp_sendstr(r,"ok");
#endif
}
static void random_hex(char* out,size_t n){
    unsigned char raw[16];esp_fill_random(raw,sizeof raw);
    const char* hex="0123456789abcdef";for(size_t i=0;i<n;i++)out[i]=hex[(raw[i/2]>>(i%2?0:4))&15];out[n]='\0';
}
static void station_event(void*,esp_event_base_t base,int32_t id,void*){
    if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
        esp_netif_ip_info_t info{};
        if(!sta_netif||esp_netif_get_ip_info(sta_netif,&info)!=ESP_OK||
           !dotdock_private_ipv4(host_ipv4(info.ip))||!host_ipv4(info.netmask)||
           ((host_ipv4(info.ip)^0xc0a80401u)&host_ipv4(info.netmask)&0xffffff00u)==0){
            station_ready.store(false);esp_wifi_disconnect();
            printf("DD station refused overlapping or public subnet\n");return;
        }
        station_ready.store(true);
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
        // Public-info bench only, standard ESP-IDF station persistence. No
        // network password leaves this board or is logged. Production private
        // firmware uses the separate hardware-root-protected Wi-Fi store.
        if(persist_station_after_dhcp.exchange(false)){
            wifi_config_t saved{};wifi_ap_record_t ap{};
            if(esp_wifi_get_config(WIFI_IF_STA,&saved)==ESP_OK&&esp_wifi_sta_get_ap_info(&ap)==ESP_OK&&
               saved.sta.ssid[0]&&saved.sta.password[0]&&std::memcmp(saved.sta.ssid,ap.ssid,sizeof saved.sta.ssid)==0){
                const bool ok=publicTestSaveWifi(saved);
                if(ok)station_profile_configured.store(true);
                printf("DD station profile persisted=%d (public bench)\n",ok);
            }
            ddprod::wipe(std::span<uint8_t>(reinterpret_cast<uint8_t*>(&saved),sizeof saved));
        }
#endif
#endif
        printf("DD station connected (outbound network available)\n");
    }
    if(base==WIFI_EVENT&&id==WIFI_EVENT_STA_DISCONNECTED){
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
        station_ready.store(false);
#endif
        printf("DD station disconnected\n");
    }
}
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
// Only the owner connected to the isolated WPA2 setup AP can submit a
// credential or read the disposable LAN viewing secret. No NVS and no logs.
static esp_err_t wifi_setup(httpd_req_t* r){
    if(!ap_socket(r)||!exact_header(r,"X-DotDock-Bench",token))return forbid(r);
    headers(r);
    if(r->method==HTTP_GET){
        esp_netif_ip_info_t info{};
        if(!station_info(info))return httpd_resp_sendstr(r,"Not connected yet. Rejoin the DotDock setup Wi-Fi if needed.");
        uint32_t ip=host_ipv4(info.ip),mask=host_ipv4(info.netmask);
        if(!dotdock_private_ipv4(ip)||!mask|| ( (ip^0xc0a80401u)&mask&0xffffff00u )==0)
            return httpd_resp_sendstr(r,"Connected, but LAN viewer is unavailable on this subnet.");
        char url[80];snprintf(url,sizeof url,"http://" IPSTR "#%s",IP2STR(&info.ip),lan_token);
        return httpd_resp_sendstr(r,url);
    }
    if(!exact_header(r,"Origin","http://192.168.4.1")||!exact_header(r,"Content-Type","application/octet-stream")||
       r->content_len<11||r->content_len>97)return forbid(r);
    uint8_t bytes[97]{};wifi_config_t cfg{};size_t received=0;bool ok=false;
    while(received<r->content_len){
        int n=httpd_req_recv(r,reinterpret_cast<char*>(bytes+received),r->content_len-received);
        if(n<=0)break;
        received+=n;
    }
    const size_t ssid=bytes[0],pw=bytes[1];
    if(received==r->content_len&&ssid>=1&&ssid<=32&&pw>=8&&pw<=63&&received==ssid+pw+2&&
       !memchr(bytes+2,0,ssid+pw)){
        memcpy(cfg.sta.ssid,bytes+2,ssid);memcpy(cfg.sta.password,bytes+2+ssid,pw);
        cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;
        station_ready.store(false);esp_wifi_disconnect();
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
        station_profile_configured.store(false);persist_station_after_dhcp.store(true);
#endif
        ok=esp_wifi_set_config(WIFI_IF_STA,&cfg)==ESP_OK&&esp_wifi_connect()==ESP_OK;
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
        if(!ok)persist_station_after_dhcp.store(false);
#endif
    }
    // Volatile wiping prevents optimized-away zeroing of credential buffers.
    for(volatile uint8_t* p=bytes;p<bytes+sizeof bytes;++p)*p=0;
    auto* c=reinterpret_cast<volatile uint8_t*>(&cfg);for(size_t i=0;i<sizeof cfg;++i)c[i]=0;
    if(!ok){httpd_resp_set_status(r,"400 Bad Request");return httpd_resp_sendstr(r,"Wi-Fi setup rejected");}
    return httpd_resp_sendstr(r,"Joining. Wait a few seconds, then check connection.");
}
#endif
static int hex_nibble(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;return -1;}
static bool decode_hex(const char* s,uint8_t* out,size_t cap,size_t* len){
    const size_t n=strlen(s);
    if(n%2||n/2>cap)return false;
    for(size_t i=0;i<n;i+=2){int a=hex_nibble(s[i]),b=hex_nibble(s[i+1]);if(a<0||b<0)return false;out[i/2]=(a<<4)|b;if(out[i/2]==0)return false;}
    *len=n/2;return true;
}
// Local USB-UART only, no browser endpoint for Wi-Fi credentials and no NVS storage.
// "STA <hex SSID> <hex WPA2 password>"; caller's terminal must not echo.
static void serial_config(void*){
    if(uart_driver_install(UART_NUM_0,512,0,0,nullptr,0)!=ESP_OK){printf("DD serial setup unavailable\n");vTaskDelete(nullptr);return;}
    char line[208]{};size_t used=0;bool overflow=false;
    for(;;){
        uint8_t ch;int n=uart_read_bytes(UART_NUM_0,&ch,1,pdMS_TO_TICKS(100));
        if(n!=1)continue;
        if(ch!='\n'&&ch!='\r'){if(used<sizeof line-1)line[used++]=ch;else overflow=true;continue;}
        if(!used&&!overflow)continue;
        line[used]='\0';
        bool ok=false;
        if(!overflow&&strncmp(line,"STA ",4)==0){
            char* space=strchr(line+4,' ');
            if(space){*space='\0';wifi_config_t station{};size_t len1=0,len2=0;
                if(decode_hex(line+4,station.sta.ssid,sizeof station.sta.ssid,&len1)&&len1>=1&&
                   decode_hex(space+1,station.sta.password,sizeof station.sta.password,&len2)&&len2>=8&&len2<=63){
                    station.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;station.sta.pmf_cfg.capable=true;
                    esp_wifi_disconnect();
                    ok=esp_wifi_set_config(WIFI_IF_STA,&station)==ESP_OK&&esp_wifi_connect()==ESP_OK;
                }
                memset(&station,0,sizeof station);
            }
        }else if(!overflow&&strcmp(line,"DISCONNECT")==0){esp_wifi_disconnect();wifi_config_t empty{};esp_wifi_set_config(WIFI_IF_STA,&empty);ok=true;}
        memset(line,0,sizeof line);used=0;overflow=false;
        printf(ok?"DD station command accepted\n":"DD station command rejected\n");
    }
}
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
static bool wifi_nonce(const char* p){if(!p||strlen(p)!=32)return false;for(size_t i=0;i<32;i++)if(hex_nibble(p[i])<0)return false;return true;}
static void durable_wifi_uart(void*){
    if(uart_driver_install(UART_NUM_0,1024,0,0,nullptr,0)!=ESP_OK){printf("DD durable Wi-Fi USB unavailable\n");vTaskDelete(nullptr);return;}
    char line[272]{};size_t used=0;bool overflow=false;
    for(;;){
        uint8_t ch;const int n=uart_read_bytes(UART_NUM_0,&ch,1,pdMS_TO_TICKS(100));if(n!=1)continue;
        if(ch!='\n'&&ch!='\r'){if(used<sizeof line-1)line[used++]=char(ch);else overflow=true;continue;}
        if(!used&&!overflow)continue;
        line[used]='\0';
        if(!overflow&&strncmp(line,"DDWIFI1 ",8)==0){
            char* id=line+8;char* op=std::strchr(id,' ');
            if(op){*op++='\0';if(wifi_nonce(id)){
                if(std::strcmp(op,"STATUS")==0){
                    esp_netif_ip_info_t info{};
                    if(station_info(info)){
                        if(station_profile_configured.load())printf("DDWIFI1 %s CONNECTED_SAVED " IPSTR " %s\n",id,IP2STR(&info.ip),lan_token);
                        else printf("DDWIFI1 %s CONNECTED_UNSAVED\n",id);
                    }else printf("DDWIFI1 %s WAITING\n",id);
                }else if(strncmp(op,"SET ",4)==0){
                    char* ssid=op+4;char* pw=std::strchr(ssid,' ');bool ok=false;wifi_config_t sta{};size_t sl=0,pl=0;
                    if(pw){*pw++='\0';if(decode_hex(ssid,sta.sta.ssid,sizeof sta.sta.ssid,&sl)&&sl>=1&&decode_hex(pw,sta.sta.password,sizeof sta.sta.password,&pl)&&pl>=8&&pl<=63){
                        sta.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;sta.sta.pmf_cfg.capable=true;
                        station_ready.store(false);station_profile_configured.store(false);persist_station_after_dhcp.store(true);esp_wifi_disconnect();
                        ok=esp_wifi_set_config(WIFI_IF_STA,&sta)==ESP_OK&&esp_wifi_connect()==ESP_OK;
                        if(!ok)persist_station_after_dhcp.store(false);
                    }}
                    ddprod::wipe(std::span<uint8_t>(reinterpret_cast<uint8_t*>(&sta),sizeof sta));printf("DDWIFI1 %s %s\n",id,ok?"ACCEPTED":"REJECTED");
                }
            }}
        }
        for(volatile char& c:line)c=0;
        used=0;overflow=false;
    }
}
#endif
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
// Serial worker owns framing and hash check; HTTPD owns *all* LVGL access.
// Static single outstanding job keeps queue callback memory valid even on timeout.
struct UsbMemory { size_t free=0,largest=0,min_free=0; };
static UsbMemory usb_memory(){
    constexpr auto caps=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    return {heap_caps_get_free_size(caps),heap_caps_get_largest_free_block(caps),heap_caps_get_minimum_free_size(caps)};
}
struct UsbJob{ddusb::Frame frame;std::atomic<bool> done{true},cancelled{false};uint64_t deadline=0;bool accepted=false,covered=false;
    UsbMemory before{},after{};uint64_t render_us=0;
};
static UsbJob usb_job;
static constexpr std::string_view usb_neutral=R"json({"version":1,"view_id":"sample-cleared","title":"SAMPLE: cleared","nodes":[{"type":"text","text":"USB bench view cleared."}]})json";
static bool digest_ok(const ddusb::Frame& f){
    unsigned char bytes[32];size_t n=0;char out[65];constexpr char table[]="0123456789abcdef";
    if(psa_crypto_init()!=PSA_SUCCESS||psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(f.payload.data()),f.payload.size(),bytes,sizeof bytes,&n)!=PSA_SUCCESS||n!=sizeof bytes)return false;
    for(size_t i=0;i<n;i++){out[i*2]=table[bytes[i]>>4];out[i*2+1]=table[bytes[i]&15];}out[64]='\0';return f.digest==out;
}
static bool safe_view(std::string_view value){return bool(wisp::shell::dotdock::validate_scene(value));}
static void usb_clear(){home->show_view(usb_neutral);home->refresh();lv_refr_now(display);usb_current_id.clear();}
static void usb_render(void* raw){
    auto& j=*static_cast<UsbJob*>(raw);
    if(private_frame_gate.publicPixels()&&!j.cancelled.load()&&wisp::os::now_ms()<j.deadline){
        if(j.frame.kind==ddusb::Kind::Cancel){if(usb_current_id==j.frame.id){usb_clear();j.accepted=true;}}
        else {
            const auto began=esp_timer_get_time();j.before=usb_memory();
            if(safe_view(j.frame.payload)&&!j.cancelled.load()){
            // Revalidate native scene before changing the existing view. Direct USB, no Dot action.
            auto result=home->show_view(j.frame.payload);j.accepted=bool(result);
            if(j.accepted){usb_current_id=j.frame.id;home->refresh();lv_timer_handler();usb_coverage.fill(0);usb_pixels=0;usb_capture_ok=true;usb_capture=true;lv_obj_invalidate(root);lv_refr_now(display);usb_capture=false;
                j.covered=usb_capture_ok&&usb_pixels==static_cast<size_t>(Width)*Height;
                if(j.cancelled.load()||!j.covered||wisp::os::now_ms()>=j.deadline){usb_clear();j.accepted=false;}}
            }
            j.after=usb_memory();j.render_us=esp_timer_get_time()-began;
        }
    }
    j.done.store(true,std::memory_order_release);
}
#if defined(DOTDOCK_HEADLESS_MAILBOX_QA) && CONFIG_IDF_TARGET_ESP32S3
// Must run on the sole LVGL/HTTPD UI task, after production owner identity,
// boot-protected storage, explicit consent and verified owner display route.
// This function is not invoked in the currently compiled public bench.
static bool capture_private_native(ddprod::NativeRuntime& runtime,std::string_view authenticatedView,ddprod::FramePacket& packet,bool protectedStorage,bool ownerConsent,bool secureViewer){
    if(frame_request||usb_capture||!private_frame_gate.enter(runtime.isLinked(),protectedStorage,ownerConsent,secureViewer))return false;
    if(!runtime.renderPrivate(*home,authenticatedView,true))return false;
    ddprod::EspFrameSession session;if(!runtime.beginNativeFrame(session))return false;
    home->refresh();lv_timer_handler();lv_obj_invalidate(root);private_capture=&session;lv_refr_now(display);
    const bool complete=private_capture==&session;private_capture=nullptr;
    return complete&&runtime.finishNativeFrame(session,packet);
    // Network task may now call runtime.publishNativeFrame(packet). Only its
    // exact authenticated receipt permits renderedVoice() on a voice frame.
}
#endif
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
// Explicit public-information hardware-test profile. Never accept owner
// status snapshots on the headless LAN viewer, nor use a legacy USB reply.
// Generic builds are unconfigured unless the builder explicitly supplies a Site.
#ifndef DOTDOCK_HEADLESS_RELAY_ORIGIN
#define DOTDOCK_HEADLESS_RELAY_ORIGIN ""
#endif
static constexpr std::string_view relayOrigin=DOTDOCK_HEADLESS_RELAY_ORIGIN;
using DDHome=wisp::shell::DotDockHome;
struct DurableAction{DDHome::PairAction action;unsigned generation;};
static QueueHandle_t durable_actions=nullptr;
static std::atomic<bool> clock_synced{false};
static uint64_t durable_now(){
    if(!clock_synced.load())return 0;
    timeval t{};if(gettimeofday(&t,nullptr)!=0||t.tv_sec<1600000000)return 0;
    return uint64_t(t.tv_sec)*1000+uint64_t(t.tv_usec)/1000;
}
struct DurableUiJob{
    ddprod::NativeRuntime* runtime=nullptr;
    DDHome::PairUi state=DDHome::PairUi::Idle;
    unsigned generation=0;std::string value;
    bool updatePair=false,updateLink=false,linked=false,render=false,accepted=false;
    int voiceState=-1;
    std::atomic<bool> done{true};
};
static DurableUiJob durable_ui;
static void do_durable_ui(void* raw){
    auto& j=*static_cast<DurableUiJob*>(raw);
    if(j.updateLink)home->set_durable_device_link(j.linked);
    if(j.voiceState>=0)home->set_durable_voice_state(static_cast<DDHome::DurableVoiceUi>(j.voiceState));
    if(j.updatePair){
        const bool accepted=home->pairing_qa_update(j.generation,j.state,j.value);
        if(accepted&&j.state==DDHome::PairUi::Offer){
            auto x=wisp::from_json(j.value,2);if(x&&x.value().type()==wisp::Value::Type::Map){
                const auto* id=x.value().find("pairId"),*key=x.value().find("devicePublicKey"),*ex=x.value().find("expires");
                if(id&&key&&ex&&id->type()==wisp::Value::Type::String&&key->type()==wisp::Value::Type::String&&ex->type()==wisp::Value::Type::Int)
                    durable_offer_url=wisp::shell::pairing_qa_qr(relayOrigin,id->as_string(),key->as_string(),uint64_t(ex->as_int()));
            }
        }else if(j.state==DDHome::PairUi::Failed||j.state==DDHome::PairUi::Active)durable_offer_url.clear();
    }
    if(j.render&&j.runtime&&private_frame_gate.publicPixels()){
        // This profile only renders authenticated, request-bound public voice
        // answers. Device status/account snapshots are explicitly rejected.
        j.accepted=j.runtime->renderPublicVoice(*home,j.value);
        if(j.accepted){
            home->refresh();lv_timer_handler();usb_coverage.fill(0);usb_pixels=0;usb_capture_ok=true;usb_capture=true;
            lv_obj_invalidate(root);lv_refr_now(display);usb_capture=false;
            j.accepted=usb_capture_ok&&usb_pixels==size_t(Width)*Height;
        }
    }
    j.value.clear();j.done.store(true,std::memory_order_release);
}
static bool send_durable_ui(httpd_handle_t server,ddprod::NativeRuntime* runtime,DDHome::PairUi state,unsigned gen,std::string value,bool pair,bool link,bool linked,bool render,int voiceState=-1){
    auto& j=durable_ui;if(!j.done.load(std::memory_order_acquire))return false;
    j.runtime=runtime;j.state=state;j.generation=gen;j.value=std::move(value);j.updatePair=pair;j.updateLink=link;j.linked=linked;j.render=render;j.voiceState=voiceState;j.accepted=false;j.done.store(false,std::memory_order_release);
    if(httpd_queue_work(server,do_durable_ui,&j)!=ESP_OK){j.value.clear();j.done.store(true);return false;}
    // Single worker owns runtime. Don't access the same runtime concurrently
    // while UI is rendering. The UI task owns all LVGL calls.
    while(!j.done.load(std::memory_order_acquire))vTaskDelay(pdMS_TO_TICKS(20));
    return j.accepted;
}
// Authenticated, owner-only HTTPS alternate display. On this unprotected
// bench profile all device pixels remain public-information-only; never use
// this path to render private owner dashboard data.
struct MirrorUiJob {
    ddprod::NativeRuntime* runtime=nullptr;ddprod::MirrorCommand command{};ddprod::FramePacket packet;
    bool accepted=false;std::atomic<bool> done{true};
};
static MirrorUiJob mirror_ui;
static void do_mirror_ui(void* raw){
    auto& j=*static_cast<MirrorUiJob*>(raw);j.accepted=false;
    if(j.runtime&&private_frame_gate.publicPixels()&&!frame_request&&!usb_capture&&durable_now()<j.command.expires){
      if(j.command.touch()){
        px=j.command.x;py=j.command.y;pressed=true;last_touch_us=esp_timer_get_time();lv_indev_read(touch);home->refresh();lv_timer_handler();
        pressed=false;lv_indev_read(touch);home->refresh();lv_timer_handler();
      }
      // Drain an ordinary dirty-region refresh before arming the exact
      // 40-band full-frame capture. Otherwise an avatar/label invalidation
      // can flush a partial rectangle into the strict native packet.
      home->refresh();lv_timer_handler();lv_obj_invalidate(root);
      ddprod::EspFrameSession session;
      if(j.runtime->beginMirrorFrame(session,j.command.expires,home->mirror_talk_available())){
        mirror_capture=&session;lv_refr_now(display);
        const bool complete=mirror_capture==&session;mirror_capture=nullptr;
        j.accepted=complete&&j.runtime->finishNativeFrame(session,j.packet);
        if(!j.accepted)printf("DD mirror capture stage finish=%d\n",int(complete));
      }else printf("DD mirror capture stage begin rejected heap=%u largest=%u\n",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    }
    j.done.store(true,std::memory_order_release);
}
static bool run_mirror_ui(httpd_handle_t server,ddprod::NativeRuntime& runtime,ddprod::MirrorCommand command){
    auto& j=mirror_ui;if(!j.done.load(std::memory_order_acquire))return false;
    j.runtime=&runtime;j.command=command;j.accepted=false;j.done.store(false,std::memory_order_release);
    if(httpd_queue_work(server,do_mirror_ui,&j)!=ESP_OK){j.done.store(true);return false;}
    while(!j.done.load(std::memory_order_acquire))vTaskDelay(pdMS_TO_TICKS(20));
    if(!j.accepted){printf("DD mirror native frame rejected\n");return false;}
    const auto sz=j.packet.wire.size();const bool sent=runtime.publishNativeFrame(j.packet);
    ddprod::wipe(j.packet.wire);std::vector<uint8_t>().swap(j.packet.wire);
    printf("DD mirror native frame bytes=%u accepted=%d\n",unsigned(sz),sent);return sent;
}
static void durable_network(void* raw){
    const auto server=static_cast<httpd_handle_t>(raw);
    nvs_handle_t handle=0;if(nvs_open("dd_pubbench",NVS_READWRITE,&handle)!=ESP_OK){printf("DD DURABLE storage unavailable\n");vTaskDelete(nullptr);return;}
    PublicTestLinkStore storage(handle);
    ddprod::NativeRuntime runtime(storage,relayOrigin,durable_now);
    bool linked=runtime.restore(),sntp_started=false;uint64_t reconnect_at=0,mirrorNext=0,mirrorLast=0;bool mirrorDirty=true;unsigned gen=0;
    auto seen=runtime.enrollmentStep();bool renderedReply=false;
    send_durable_ui(server,&runtime,DDHome::PairUi::Idle,0,{},false,true,linked,false);
    printf("DD durable public test restored=%d\n",linked);
    for(;;){
        if(!station_ready.load()){
            if(station_profile_configured.load()&&wisp::os::now_ms()>=reconnect_at){esp_wifi_connect();reconnect_at=wisp::os::now_ms()+8000;}
            vTaskDelay(pdMS_TO_TICKS(250));continue;
        }
        if(!sntp_started){esp_sntp_config_t c=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");sntp_started=esp_netif_sntp_init(&c)==ESP_OK;}
        if(!clock_synced.load()&&sntp_started&&esp_netif_sntp_sync_wait(pdMS_TO_TICKS(1000))==ESP_OK)clock_synced.store(true);
        if(!durable_now()){vTaskDelay(pdMS_TO_TICKS(100));continue;}
        DurableAction a{};
        while(xQueueReceive(durable_actions,&a,0)==pdTRUE){
            if(a.action==DDHome::PairAction::Begin){
                gen=a.generation;if(runtime.startEnrollment()){seen=runtime.enrollmentStep();send_durable_ui(server,&runtime,DDHome::PairUi::Offer,gen,runtime.offer(),true,false,false,false);}
                else send_durable_ui(server,&runtime,DDHome::PairUi::Failed,gen,{},true,false,false,false);
            }else if(a.action==DDHome::PairAction::CompareConfirmed&&gen==a.generation){
                const std::string compare(runtime.compareCode());if(compare.size()!=6||!runtime.compare(compare))send_durable_ui(server,&runtime,DDHome::PairUi::Failed,gen,{},true,false,false,false);
                seen=runtime.enrollmentStep();
            }else if(a.action==DDHome::PairAction::Cancel&&gen==a.generation){runtime.cancelEnrollment();seen=runtime.enrollmentStep();}
            else if(a.action==DDHome::PairAction::Sample&&runtime.isLinked()){
                const bool wasWaiting=runtime.waitingVoice();const bool ok=wasWaiting||runtime.pushToTalk();if(!wasWaiting)renderedReply=false;
                send_durable_ui(server,&runtime,DDHome::PairUi::Idle,gen,{},false,false,false,false,int(ok?DDHome::DurableVoiceUi::WaitingPhone:DDHome::DurableVoiceUi::Unavailable));
                printf("DD durable voice requested=%d\n",ok);
            }
        }
        const bool beforeWait=runtime.waitingVoice();std::string view;const bool got=runtime.tick(view);const bool afterWait=runtime.waitingVoice();
        if(!beforeWait&&afterWait){renderedReply=false;send_durable_ui(server,&runtime,DDHome::PairUi::Idle,gen,{},false,false,false,false,int(DDHome::DurableVoiceUi::WaitingPhone));}
        if(beforeWait&&!afterWait)send_durable_ui(server,&runtime,DDHome::PairUi::Idle,gen,{},false,false,false,false,int(renderedReply?DDHome::DurableVoiceUi::Idle:DDHome::DurableVoiceUi::TimedOut));
        const auto step=runtime.enrollmentStep();
        if(step!=seen){
            if(step==ddprod::EnrollmentStep::Compare)send_durable_ui(server,&runtime,DDHome::PairUi::Compare,gen,std::string(runtime.compareCode()),true,false,false,false);
            else if(step==ddprod::EnrollmentStep::Active){linked=true;send_durable_ui(server,&runtime,DDHome::PairUi::Active,gen,{},true,true,true,false);printf("DD DURABLE OWNER LINK ACTIVE\n");}
            else if(step==ddprod::EnrollmentStep::Failed)send_durable_ui(server,&runtime,DDHome::PairUi::Failed,gen,{},true,false,false,false);
            seen=step;
        }
        if(got&&runtime.waitingVoice()){
            const bool rendered=send_durable_ui(server,&runtime,DDHome::PairUi::Idle,gen,std::move(view),false,false,false,true);
            if(rendered){mirrorDirty=true;renderedReply=true;runtime.renderedVoice();printf("DD DURABLE PUBLIC REPLY RENDERED\n");}
            else printf("DD durable reply render rejected\n");
        }
        if(runtime.isLinked()&&durable_now()>=mirrorNext){
            ddprod::MirrorCommand cmd{};
            const bool active=runtime.pollMirror(cmd);
            const auto now=durable_now();
            if(active&&(cmd.touch()||mirrorDirty||!mirrorLast||now-mirrorLast>=5000)){
                if(run_mirror_ui(server,runtime,cmd)){mirrorLast=durable_now();mirrorDirty=false;}
            }
            if(!active){mirrorLast=0;mirrorDirty=true;}
            // Faster polling only while the signed short-lived mirror lease is
            // active; leave the dormant device's network cadence unchanged.
            mirrorNext=durable_now()+(active?1000:4000);
        }
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}
#endif
static void serial_out(std::string_view s){uart_write_bytes(UART_NUM_0,s.data(),s.size());}
static void serial_usb(void*){
    if(uart_driver_install(UART_NUM_0,1024,0,0,nullptr,0)!=ESP_OK){printf("DD USB bridge unavailable\n");vTaskDelete(nullptr);return;}
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
    ddusb::Parser parser(true,true);
    ddmail::PairingClient pair_client;
    uint64_t voiceRefUtc=0,voiceRefMono=0,voiceNext=0,voiceEnd=0;
#elif defined(DOTDOCK_HEADLESS_LAN_BENCH)
    ddusb::Parser parser(true);
#else
    ddusb::Parser parser;
#endif
    ddusb::Seen seen;
    #ifdef DOTDOCK_HEADLESS_LAN_BENCH
    serial_out("DDUSB1 READY UART0 LAN_PUBLIC_BENCH\n");
#else
    serial_out("DDUSB1 READY UART0 AP_ONLY\n");
#endif
    for(;;){uint8_t ch;const int n=uart_read_bytes(UART_NUM_0,&ch,1,pdMS_TO_TICKS(100));auto f=n==1?parser.feed(ch,wisp::os::now_ms()):parser.tick(wisp::os::now_ms());
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
        // Auto-poll the exact voice request on the native board. The USB
        // command only starts a screenless bench session, never fetches the
        // answer on the PC. UTC uses the initial trusted clock + monotonic time.
        if(f.kind==ddusb::Kind::None&&voiceEnd){
            const auto mono=wisp::os::now_ms(),utc=voiceRefUtc+(mono-voiceRefMono);
            if(utc>=voiceEnd||pair_client.step()!=ddmail::PairStep::Active){voiceEnd=0;}
            else if(mono>=voiceNext&&station_ready.load()){
                voiceNext=mono+2000;std::string request;uint64_t seq=0;
                if(pair_client.fetch_phone_voice(utc,f.payload,seq,request)){
                    voiceEnd=0;unsigned char hash[32];size_t got=0;
                    if(!safe_view(f.payload)||psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(f.payload.data()),f.payload.size(),hash,sizeof hash,&got)!=PSA_SUCCESS||got!=sizeof hash){for(volatile char& ch:f.payload)ch=0;serial_out("DDPAIR1 ERROR VOICE_DISPLAY\n");continue;}
                    constexpr char hx[]="0123456789abcdef";f.digest.assign(64,'0');for(size_t j=0;j<32;++j){f.digest[2*j]=hx[hash[j]>>4];f.digest[2*j+1]=hx[hash[j]&15];}
                    f.kind=ddusb::Kind::InternalView;f.id=request;
                    serial_out("DDPAIR1 "+request+" voice_fetched "+std::to_string(seq)+" "+f.digest+"\n");
                }
            }
        }
#endif
        if(f.kind==ddusb::Kind::None)continue;
        if(!private_frame_gate.publicPixels()){for(volatile char& ch:f.payload)ch=0;continue;}
        if(f.kind==ddusb::Kind::Error){serial_out("DDUSB1 ERROR FRAME\n");continue;}
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
        if(f.kind==ddusb::Kind::WifiStatus){
            esp_netif_ip_info_t info{};
            if(station_info(info)){
                char url[80];snprintf(url,sizeof url,"http://" IPSTR "#%s",IP2STR(&info.ip),lan_token);
                serial_out("DDUSB1 WIFI_STATUS "+f.id+" CONNECTED "+url+"\n");
            }else serial_out("DDUSB1 WIFI_STATUS "+f.id+" PENDING\n");
            continue;
        }
        if(f.kind==ddusb::Kind::Wifi){
            wifi_config_t cfg{};bool ok=false;
            if(digest_ok(f)){
                auto split=f.payload.find(' ');
                if(split!=std::string::npos&&f.payload.find(' ',split+1)==std::string::npos){
                    f.payload[split]='\0';size_t n=0,p=0;
                    if(decode_hex(f.payload.c_str(),cfg.sta.ssid,sizeof cfg.sta.ssid,&n)&&n>=1&&
                       decode_hex(f.payload.c_str()+split+1,cfg.sta.password,sizeof cfg.sta.password,&p)&&p>=8&&p<=63){
                        cfg.sta.threshold.authmode=WIFI_AUTH_WPA2_PSK;cfg.sta.pmf_cfg.capable=true;
                        station_ready.store(false);esp_wifi_disconnect();
                        ok=esp_wifi_set_config(WIFI_IF_STA,&cfg)==ESP_OK&&esp_wifi_connect()==ESP_OK;
                    }
                }
            }
            auto* c=reinterpret_cast<volatile uint8_t*>(&cfg);for(size_t i=0;i<sizeof cfg;++i)c[i]=0;
            for(volatile char& v:f.payload)v=0;
            serial_out("DDUSB1 WIFI "+f.id+(ok?" ACCEPTED\n":" REJECTED\n"));
            continue;
        }
#endif
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
        if(f.kind==ddusb::Kind::Pairing){
            // Synthetic commissioning over physical USB. No host-supplied key;
            // device generates its own volatile ECDH key and reads public response.
            ddmail::PairCommand cmd;const auto before=pair_client.step();
            const bool parsed=digest_ok(f)&&station_ready.load()&&ddmail::parse_pair_command(f.payload,cmd);
            for(volatile char& c:f.payload)c=0;
            if(!parsed){serial_out("DDPAIR1 ERROR COMMAND\n");continue;}
            if(cmd.action=="event"){
                const auto outcome=pair_client.poll_event(cmd.utc_ms);
                if(outcome==ddmail::EventPumpResult::Failed){serial_out("DDPAIR1 ERROR EVENT\n");continue;}
                serial_out("DDPAIR1 "+f.id+(outcome==ddmail::EventPumpResult::Sent?" event_sent\n":" event_empty\n"));continue;
            }
            if(cmd.action=="phone_voice"){
                std::string request;uint64_t expires=0;const auto started=wisp::os::now_ms();
                if(!pair_client.request_phone_voice(cmd.utc_ms,request,expires)){serial_out("DDPAIR1 ERROR PHONE_VOICE_REQUEST\n");continue;}
                voiceRefUtc=cmd.utc_ms;voiceRefMono=started;voiceEnd=expires;voiceNext=wisp::os::now_ms()+1000;
                // Opaque request ID only, not a microphone grant, key or account token.
                serial_out("DDPAIR1 "+f.id+" phone_voice_requested "+request+" "+std::to_string(expires)+"\n");continue;
            }
            if(cmd.action=="request"){
                std::string box,rid;
                if(!pair_client.request_sample(cmd.sample,cmd.utc_ms,box,rid)){serial_out("DDPAIR1 ERROR REQUEST\n");continue;}
                serial_out("DDPAIR1 "+f.id+" requested "+box+" "+rid+"\n");continue;
            }
            const bool voiceReading=cmd.action=="phone_voice_read",reading=cmd.action=="read"||voiceReading;
            uint64_t pairedSeq=0;std::string pairedRequest;
            if(reading){
                if(!(voiceReading?pair_client.fetch_phone_voice(cmd.utc_ms,f.payload,pairedSeq,pairedRequest):pair_client.fetch_sample(cmd.utc_ms,f.payload,pairedSeq,pairedRequest))||f.payload.size()>ddusb::MaxPayload||!safe_view(f.payload)){for(volatile char& ch:f.payload)ch=0;serial_out("DDPAIR1 ERROR READ\n");continue;}
            }else{
            bool ok=true;
            if(cmd.action=="begin"){voiceEnd=0;ok=pair_client.begin(cmd.origin,cmd.utc_ms);}
            else if(cmd.action=="poll")pair_client.poll(cmd.utc_ms);
            else if(cmd.action=="confirm")ok=pair_client.accept_code(cmd.code,cmd.utc_ms);
            else if(cmd.action=="cancel"){voiceEnd=0;pair_client.cancel();}
            for(volatile char& c:cmd.code)c=0;
            const auto after=pair_client.step();
            if(!ok)serial_out("DDPAIR1 ERROR PAIRING\n");
            std::string result="DDPAIR1 "+f.id+" "+ddmail::pairing_step_name(after);
            if(after==ddmail::PairStep::WaitingOwner)result+=" "+pair_client.public_offer_json();
            if(after==ddmail::PairStep::Compare)result+=" "+std::string(pair_client.compare_code());
            serial_out(result+"\n");
            // Native LCD/virtual pixel feedback; the public offer itself is
            // delivered over USB in this screenless QA build. No credential or
            // private account info is included in the LAN viewer.
            if(before==after&&cmd.action!="begin")continue;
            std::string value,detail;
            switch(after){
            case ddmail::PairStep::WaitingOwner:value="Link your Dot";detail="Waiting for owner to scan offer";break;
            case ddmail::PairStep::Compare:value=std::string(pair_client.compare_code());detail="Compare both codes before confirming";break;
            case ddmail::PairStep::WaitingActivation:value="Confirm on Dot";detail="Waiting for owner approval";break;
            case ddmail::PairStep::Active:value="Paired for test";detail="Secure test identity only";break;
            case ddmail::PairStep::Failed:value="Pairing expired";detail="Start a new pairing";break;
            default:value="Not paired";detail="Pairing cancelled";break;
            }
            f.payload="{\"version\":2,\"view_id\":\"qa-pairing\",\"title\":\"Secure pairing test\",\"nodes\":[{\"type\":\"hero\",\"icon\":\"check\",\"label\":\"Device setup\",\"value\":\""+value+"\",\"detail\":\""+detail+"\"}]}";
            }
            unsigned char hash[32];size_t got=0;
            if(!safe_view(f.payload)||psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(f.payload.data()),f.payload.size(),hash,sizeof hash,&got)!=PSA_SUCCESS||got!=sizeof hash){serial_out("DDPAIR1 ERROR DISPLAY\n");continue;}
            constexpr char hx[]="0123456789abcdef";f.digest.assign(64,'0');for(size_t j=0;j<32;++j){f.digest[2*j]=hx[hash[j]>>4];f.digest[2*j+1]=hx[hash[j]&15];}f.kind=ddusb::Kind::InternalView;
            if(voiceReading)voiceEnd=0;
            if(reading)serial_out("DDPAIR1 "+f.id+" fetched "+pairedRequest+" "+std::to_string(pairedSeq)+" "+f.digest+"\n");
        }
        if(f.kind==ddusb::Kind::Mailbox){
            // Commissioning only: exact cloud fixture, no real account or voice.
            // The verified decrypted ViewSpec is rendered through the same USB job.
            ddmail::TestRead setup;std::string content;uint64_t seq=0;
            bool parsed=digest_ok(f)&&station_ready.load()&&ddmail::parse_test_read(f.payload,setup);
            if(parsed&&setup.sample!=0){
                std::string request_id;bool sent=ddmail::request_test_dashboard(setup,request_id);
                ddmail::wipe(setup.reader);ddmail::wipe(setup.status);for(volatile char& c:f.payload)c=0;
                if(sent)serial_out("DDMAIL1 REQUESTED "+f.id+" "+request_id+"\n");
                else serial_out("DDMAIL1 ERROR REQUEST\n");
                continue;
            }
            bool ok=parsed&&ddmail::read_test_dashboard(setup,content,seq);
            ddmail::wipe(setup.reader);ddmail::wipe(setup.status);for(volatile char& c:f.payload)c=0;
            if(!ok||content.size()>ddusb::MaxPayload||!safe_view(content)){
                for(volatile char& c:content)c=0;
                serial_out("DDMAIL1 ERROR FETCH_OR_VALIDATE\n");continue;
            }
            unsigned char hash[32];size_t got=0;
            if(psa_hash_compute(PSA_ALG_SHA_256,reinterpret_cast<const uint8_t*>(content.data()),content.size(),hash,sizeof hash,&got)!=PSA_SUCCESS||got!=sizeof hash){
                for(volatile char& c:content)c=0;
                serial_out("DDMAIL1 ERROR DIGEST\n");continue;
            }
            constexpr char hexchars[]="0123456789abcdef";f.digest.assign(64,'0');
            for(size_t j=0;j<32;++j){f.digest[2*j]=hexchars[hash[j]>>4];f.digest[2*j+1]=hexchars[hash[j]&15];}
            f.payload=std::move(content);f.kind=ddusb::Kind::View;
            serial_out("DDMAIL1 FETCHED "+f.id+" "+std::to_string(seq)+" "+f.digest+"\n");
        }
#endif
        if(f.kind==ddusb::Kind::View||f.kind==ddusb::Kind::InternalView){if(!digest_ok(f)){serial_out("DDUSB1 ERROR DIGEST\n");continue;}if(!seen.admit(f.kind,f.id)){serial_out("DDUSB1 ERROR REPLAY_OR_CAPACITY\n");continue;}}
        // Static job remains exclusively held until callback completion. Mark timeout before emitting failure; never reuse its memory early.
        usb_job.frame=std::move(f);usb_job.deadline=wisp::os::now_ms()+5000;usb_job.accepted=usb_job.covered=false;usb_job.before={};usb_job.after={};usb_job.render_us=0;usb_job.cancelled.store(false);usb_job.done.store(false);
        if(httpd_queue_work(usb_server,usb_render,&usb_job)!=ESP_OK){usb_job.done.store(true);std::fill(usb_job.frame.payload.begin(),usb_job.frame.payload.end(),'\0');usb_job.frame={};serial_out("DDUSB1 ERROR QUEUE\n");continue;}
        const auto started=wisp::os::now_ms();bool timed=false;
        while(!usb_job.done.load(std::memory_order_acquire)){if(!timed&&wisp::os::now_ms()-started>=5000){timed=true;usb_job.cancelled.store(true);serial_out("DDUSB1 ERROR RENDER_TIMEOUT\n");}vTaskDelay(pdMS_TO_TICKS(10));}
        if(!timed){if(usb_job.accepted&&usb_job.frame.kind==ddusb::Kind::Cancel)serial_out("DDUSB1 CANCELLED "+usb_job.frame.id+"\n");
            else if(usb_job.accepted&&usb_job.covered){
                char values[112];const auto& a=usb_job.before;const auto& b=usb_job.after;
                const int count=snprintf(values,sizeof values,"%llu %u %u %u %u %u %u",static_cast<unsigned long long>(usb_job.render_us),
                    static_cast<unsigned>(a.free),static_cast<unsigned>(a.largest),static_cast<unsigned>(a.min_free),
                    static_cast<unsigned>(b.free),static_cast<unsigned>(b.largest),static_cast<unsigned>(b.min_free));
                if(count>0&&static_cast<size_t>(count)<sizeof values)
                    serial_out("DDUSB1 VIRTUAL_METRICS "+usb_job.frame.id+" "+usb_job.frame.digest+" "+values+"\n");
                serial_out("DDUSB1 ACK "+usb_job.frame.id+" "+usb_job.frame.digest+" VIRTUAL_COVERAGE 153600\n");
            }
            else serial_out("DDUSB1 ERROR RENDER\n");}
        std::fill(usb_job.frame.payload.begin(),usb_job.frame.payload.end(),'\0');usb_job.frame={};
    }
}
#endif
static void start_wifi(){
    char password[17],ssid[24];
    // Hardware RNG entropy is explicitly enabled before Wi-Fi initialization.
    bootloader_random_enable();random_hex(password,16);random_hex(token,32);
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    random_hex(lan_token,32);
#endif
    bootloader_random_disable();
    ESP_ERROR_CHECK(nvs_flash_init());ESP_ERROR_CHECK(esp_netif_init());ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
#if !defined(DOTDOCK_HEADLESS_USB_BRIDGE) || defined(DOTDOCK_HEADLESS_LAN_BENCH)
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    sta_netif=esp_netif_create_default_wifi_sta();
#else
    esp_netif_create_default_wifi_sta();
#endif
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT,IP_EVENT_STA_GOT_IP,station_event,nullptr));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT,WIFI_EVENT_STA_DISCONNECTED,station_event,nullptr));
#endif
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();ESP_ERROR_CHECK(esp_wifi_init(&init));
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    wifi_config_t saved_station{};const bool have_saved=publicTestLoadWifi(saved_station);
#endif
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
#if defined(DOTDOCK_HEADLESS_USB_BRIDGE) && !defined(DOTDOCK_HEADLESS_LAN_BENCH)
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
#else
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
#endif
    wifi_config_t ap{};
    snprintf(ssid,sizeof ssid,"DotDock-test-%.6s",token);
    memcpy(ap.ap.ssid,ssid,strlen(ssid));ap.ap.ssid_len=strlen(ssid);memcpy(ap.ap.password,password,strlen(password));
    ap.ap.channel=1;ap.ap.max_connection=1;ap.ap.authmode=WIFI_AUTH_WPA2_PSK;ap.ap.pmf_cfg.capable=true;
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP,&ap));ESP_ERROR_CHECK(esp_wifi_start());
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    if(have_saved&&esp_wifi_set_config(WIFI_IF_STA,&saved_station)==ESP_OK){station_profile_configured.store(true);esp_wifi_connect();}
    ddprod::wipe(std::span<uint8_t>(reinterpret_cast<uint8_t*>(&saved_station),sizeof saved_station));
#endif
    printf("DotDock hardware bench. Wi-Fi: %s\nPassword (temporary): %s\nOpen http://192.168.4.1 from that Wi-Fi. No real account data.\n",ssid,password);
    memset(password,0,sizeof password);
#ifndef DOTDOCK_HEADLESS_USB_BRIDGE
    if(xTaskCreate(serial_config,"dd_serial",4096,nullptr,3,nullptr)!=pdPASS)printf("DD serial provisioning unavailable\n");
#endif
}
}
extern "C" void app_main(){
#ifdef DOTDOCK_HEADLESS_MAILBOX_QA
    // A real on-device AES-GCM open of a public fixed fixture; no owner state,
    // account linkage or network authentication is inferred from this check.
    {
        ddmail::Key key{};std::array<uint8_t,128> out{};ddmail::Opened o{};
        constexpr uint64_t now=1800000000000ULL;
        const bool valid=ddmail::hex(ddmail_qa::key,key)&&
            ddmail::open(ddmail_qa::wire,ddmail_qa::box,key,now,0,ddmail::psa_decipher,out,o)&&
            o.length==strlen(ddmail_qa::raw)&&std::memcmp(out.data(),ddmail_qa::raw,o.length)==0;
        const bool replay=!ddmail::open(ddmail_qa::wire,ddmail_qa::box,key,now,1,ddmail::psa_decipher,out,o);
        key[0]^=0x80;
        const bool wrong=!ddmail::open(ddmail_qa::wire,ddmail_qa::box,key,now,0,ddmail::psa_decipher,out,o);
        ddmail::wipe(out);ddmail::wipe(key);
        printf(valid&&replay&&wrong?"DDMAIL1 SYNTHETIC CRYPTO PASS\n":"DDMAIL1 SYNTHETIC CRYPTO FAIL\n");
        // Public Node-generated cross-runtime pairing vector. This only runs in
        // synthetic QA; actual device enrollment requires user confirmation.
        ddmail::PairingSecrets pairing;ddmail::Key shared{},r{},w{},st{};std::string proof,phase;
        ddmail::PairingResponse response{ddpair_qa::box,ddpair_qa::dev,ddpair_qa::server,ddpair_qa::owner,now+120000};
        const bool vector=ddmail::hex(ddpair_qa::shared,shared)&&ddmail::hex(ddpair_qa::reader,r)&&ddmail::hex(ddpair_qa::writer,w)&&ddmail::hex(ddpair_qa::status,st)&&ddmail::derivePairing(shared,response,pairing)&&pairing.reader==r&&pairing.writer==w&&pairing.status==st&&pairing.code==ddpair_qa::code&&pairing.transcriptHash==ddpair_qa::hash&&ddmail::pairingDeviceProof(pairing,pairing.code,proof)&&proof==ddpair_qa::proof&&ddmail::pairingPhaseProof(pairing,now,"02020202020202020202020202020202",phase)&&phase==ddpair_qa::phase;
        ddmail::wipe(shared);ddmail::wipe(r);ddmail::wipe(w);ddmail::wipe(st);
        // Generate a true volatile P-256 device key and agree with the fixed public test peer.
        ddmail::PairingEphemeral eph;ddmail::PairingOffer offer;ddmail::PairingSecrets derived;
        bootloader_random_enable();bool ephemeral=eph.begin(now,offer);if(ephemeral){ddmail::PairingResponse resp{offer.pairId,offer.devicePublicKey,ddpair_qa::server,ddpair_qa::owner,offer.expires};ephemeral=eph.accept(resp,now,derived)&&derived.code.size()==6&&derived.pairId==offer.pairId;}
        bootloader_random_disable();
        printf(vector&&ephemeral?"DDPAIR1 SYNTHETIC INTEROP PASS\n":"DDPAIR1 SYNTHETIC INTEROP FAIL\n");

    }
#endif
    start_wifi();
    lv_init();lv_tick_set_cb(ticks);display=lv_display_create(Width,Height);lv_display_set_color_format(display,LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(display,tile,nullptr,sizeof tile,LV_DISPLAY_RENDER_MODE_PARTIAL);lv_display_set_flush_cb(display,flush);
    lv_display_set_default(display);lv_sysmon_hide_performance(display);
    lv_display_set_theme(display,wisp::ui::detail::install_theme(display,wisp::ui::default_font()));
    root=lv_display_get_screen_active(display);lv_theme_apply(root);
    touch=lv_indev_create();lv_indev_set_type(touch,LV_INDEV_TYPE_POINTER);lv_indev_set_display(touch,display);lv_indev_set_read_cb(touch,read_touch);
    home=std::make_unique<wisp::shell::DotDockHome>();home->start(root,{wisp::hal::ScreenShapeKind::Rect,Width,Height,0});home->enable_ptt_demo(false);
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    home->set_identity("NOVA");home->set_wifi_setup([](){},[]{return station_ready.load();});
    durable_actions=xQueueCreate(8,sizeof(DurableAction));if(durable_actions)home->set_durable_pairing([](DDHome::PairAction action,unsigned gen){DurableAction a{action,gen};xQueueSend(durable_actions,&a,0);},std::string(relayOrigin));
#endif
    httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();cfg.stack_size=12288;cfg.max_open_sockets=2;cfg.max_uri_handlers=7;cfg.recv_wait_timeout=2;cfg.send_wait_timeout=2;
    httpd_handle_t server=nullptr;ESP_ERROR_CHECK(httpd_start(&server,&cfg));
    const httpd_uri_t routes[]={{.uri="/",.method=HTTP_GET,.handler=page},{.uri="/frame",.method=HTTP_GET,.handler=frame},{.uri="/touch",.method=HTTP_POST,.handler=touch_handler},{.uri="/view",.method=HTTP_POST,.handler=view_handler}};
    for(const auto& route:routes)ESP_ERROR_CHECK(httpd_register_uri_handler(server,&route));
#ifdef DOTDOCK_HEADLESS_LAN_BENCH
    const httpd_uri_t wifi_routes[]={{.uri="/wifi",.method=HTTP_GET,.handler=wifi_setup},{.uri="/wifi",.method=HTTP_POST,.handler=wifi_setup}};
    for(const auto& route:wifi_routes)ESP_ERROR_CHECK(httpd_register_uri_handler(server,&route));
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    const httpd_uri_t pair_route={.uri="/pairing",.method=HTTP_GET,.handler=pairing_public_handler};
    ESP_ERROR_CHECK(httpd_register_uri_handler(server,&pair_route));
#endif
#endif
#ifdef DOTDOCK_HEADLESS_USB_BRIDGE
    usb_server=server;
#ifdef DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST
    // USB bench injector intentionally not started. Actual voice responses
    // come from the ESP32’s authenticated HTTPS client only.
    if(xTaskCreate(durable_wifi_uart,"dd_wifi_setup",4096,nullptr,3,nullptr)!=pdPASS)printf("DD durable Wi-Fi task unavailable\n");
    if(durable_actions&&xTaskCreate(durable_network,"dd_durable",16384,server,3,nullptr)!=pdPASS)printf("DD durable network task unavailable\n");
#elif defined(DOTDOCK_HEADLESS_MAILBOX_QA)
    if(xTaskCreate(serial_usb,"dd_usb_bench",12288,nullptr,3,nullptr)!=pdPASS)printf("DD USB bench unavailable\n");
#else
    if(xTaskCreate(serial_usb,"dd_usb_bench",4096,nullptr,3,nullptr)!=pdPASS)printf("DD USB bench unavailable\n");
#endif
#endif
}
