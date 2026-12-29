#pragma once
#ifdef ESP_PLATFORM
#include "lwip/sockets.h"
#else
#include <sys/socket.h>
#include <netinet/in.h>
#endif
#include <cstring>
#include <cstdint>

// The IDF HTTP server listens on a dual-stack socket when IPv6 is enabled.
// lwIP represents its accepted IPv4 connection as an IPv4-mapped IPv6 address.
// Accept only our AP address in either representation; never accept arbitrary IPv6.
inline bool dotdock_ap_local_address(const sockaddr_storage& local, socklen_t length) {
    constexpr unsigned char ap4[]{192,168,4,1};
    if (local.ss_family == AF_INET && length == sizeof(sockaddr_in)) {
        sockaddr_in v4{};
        std::memcpy(&v4, &local, sizeof(v4));
        return std::memcmp(&v4.sin_addr, ap4, sizeof(ap4)) == 0;
    }
#if !defined(ESP_PLATFORM) || CONFIG_LWIP_IPV6
    constexpr unsigned char ap6[]{0,0,0,0,0,0,0,0,0,0,0xff,0xff,192,168,4,1};
    if (local.ss_family == AF_INET6 && length == sizeof(sockaddr_in6)) {
        sockaddr_in6 v6{};
        std::memcpy(&v6, &local, sizeof(v6));
        return v6.sin6_scope_id == 0 && std::memcmp(&v6.sin6_addr, ap6, sizeof(ap6)) == 0;
    }
#endif
    return false;
}


// IPv4 in network byte order, normalized to an integer for comparisons.
inline uint32_t dotdock_socket_ipv4(const sockaddr_storage& local, socklen_t length) {
    unsigned char ip[4]{};
    if (local.ss_family == AF_INET && length == sizeof(sockaddr_in)) {
        sockaddr_in a{}; std::memcpy(&a,&local,sizeof a); std::memcpy(ip,&a.sin_addr,4);
    }
#if !defined(ESP_PLATFORM) || CONFIG_LWIP_IPV6
    else if(local.ss_family==AF_INET6 && length==sizeof(sockaddr_in6)) {
        sockaddr_in6 a{}; std::memcpy(&a,&local,sizeof a);
        constexpr unsigned char prefix[]{0,0,0,0,0,0,0,0,0,0,0xff,0xff};
        if(a.sin6_scope_id || std::memcmp(&a.sin6_addr,prefix,12)) return 0;
        std::memcpy(ip,reinterpret_cast<const unsigned char*>(&a.sin6_addr)+12,4);
    }
#endif
    else return 0;
    return (uint32_t(ip[0])<<24)|(uint32_t(ip[1])<<16)|(uint32_t(ip[2])<<8)|ip[3];
}
inline bool dotdock_private_ipv4(uint32_t ip) {
    return (ip>>24)==10 || (ip>>20)==0xac1 || (ip>>16)==0xc0a8;
}
inline bool dotdock_lan_peer(uint32_t station, uint32_t mask, uint32_t local, uint32_t peer) {
    constexpr uint32_t ap=0xc0a80401,apmask=0xffffff00;
    if(!dotdock_private_ipv4(station)||!dotdock_private_ipv4(peer)||local!=station||!mask||mask==0xffffffffu) return false;
    // Exclude overlap with provisioning AP, invalid masks and subnet/broadcast endpoints.
    const uint32_t inv=~mask;
    if((inv&(inv+1u))!=0 || ((station^ap)&mask&apmask)==0) return false;
    if((peer&mask)!=(station&mask)||peer==station||(peer&inv)==0||(peer&inv)==inv) return false;
    return (station&inv)!=0&&(station&inv)!=inv;
}
