#pragma once
#include "pinned_peer.h"
#define DD_DNS_WIRE_CAP 512u
#define DD_DNS_ANSWERS 8u
/* DNS wire only. No sockets; validate each answer from the trusted resolver,
 * reject partial/malformed/mixed or nonpublic answers; require matching query. */
typedef struct {uint8_t bytes[DD_DNS_ANSWERS][16];size_t count;} dd_dns_answers;
bool dd_dns_public_v6(const uint8_t addr[16]);
bool dd_dns_query(uint8_t *wire,size_t cap,size_t *n,uint16_t id,const char *host,uint16_t type);
bool dd_dns_parse(const uint8_t *wire,size_t n,uint16_t id,const char *host,uint16_t type,dd_dns_answers *out);
