#include "main/ap_address.hpp"
#include <arpa/inet.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
static void require(bool result) { if (!result) std::abort(); }
static sockaddr_storage v4(const char* text) {
    sockaddr_in a{}; a.sin_family=AF_INET; require(inet_pton(AF_INET,text,&a.sin_addr)==1);
    sockaddr_storage s{}; std::memcpy(&s,&a,sizeof(a)); return s;
}
static sockaddr_storage v6(const char* text, unsigned scope=0) {
    sockaddr_in6 a{}; a.sin6_family=AF_INET6; a.sin6_scope_id=scope; require(inet_pton(AF_INET6,text,&a.sin6_addr)==1);
    sockaddr_storage s{}; std::memcpy(&s,&a,sizeof(a)); return s;
}
int main() {
    require(dotdock_ap_local_address(v4("192.168.4.1"),sizeof(sockaddr_in)));
    require(dotdock_ap_local_address(v6("::ffff:192.168.4.1"),sizeof(sockaddr_in6)));
    for (auto address : {"192.168.4.2","192.168.1.1","127.0.0.1","0.0.0.0","192.168.4.0"}) require(!dotdock_ap_local_address(v4(address),sizeof(sockaddr_in)));
    for (auto address : {"::ffff:192.168.4.2","::ffff:127.0.0.1","::192.168.4.1","::1","::","fe80::1","2001:db8::1"}) require(!dotdock_ap_local_address(v6(address),sizeof(sockaddr_in6)));
    require(!dotdock_ap_local_address(v6("::ffff:192.168.4.1",1),sizeof(sockaddr_in6)));
    require(!dotdock_ap_local_address(v6("::ffff:192.168.4.1"),sizeof(sockaddr_in)));
    require(!dotdock_ap_local_address(v4("192.168.4.1"),0));
    require(!dotdock_ap_local_address(v4("192.168.4.1"),sizeof(sockaddr_storage)));
    require(!dotdock_ap_local_address(sockaddr_storage{},sizeof(sockaddr_storage)));
    require(dotdock_socket_ipv4(v4("192.168.1.20"),sizeof(sockaddr_in))==0xc0a80114);
    require(dotdock_socket_ipv4(v6("::ffff:192.168.1.20"),sizeof(sockaddr_in6))==0xc0a80114);
    require(!dotdock_socket_ipv4(v6("::ffff:192.168.1.20",1),sizeof(sockaddr_in6)));
    require(!dotdock_socket_ipv4(v6("2001:db8::1"),sizeof(sockaddr_in6)));
    constexpr uint32_t station=0xc0a80114, peer=0xc0a80133, mask=0xffffff00;
    require(dotdock_lan_peer(station,mask,station,peer));
    require(dotdock_lan_peer(0x0a000002,mask,0x0a000002,0x0a000003));
    require(!dotdock_lan_peer(station,mask,station,0xc0a80201));
    require(!dotdock_lan_peer(station,mask,0xc0a80401,peer));
    require(!dotdock_lan_peer(station,mask,station,0x08080808));
    require(!dotdock_lan_peer(station,0xffff0000,station,peer));
    require(!dotdock_lan_peer(0xc0a80420,mask,0xc0a80420,0xc0a80422));
    require(!dotdock_lan_peer(station,0xff00ff00,station,peer));
    require(!dotdock_lan_peer(station,0,station,peer));
    require(!dotdock_lan_peer(station,mask,station,0xc0a801ff));
    require(!dotdock_lan_peer(station,mask,station,0xc0a80100));
    require(!dotdock_lan_peer(station,mask,station,station));
    std::puts("AP/LAN address fixtures passed (35 cases)");
}
