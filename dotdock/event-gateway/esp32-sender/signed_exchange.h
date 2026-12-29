#pragma once
#include "http_bounds.h"
#include <stdint.h>
/* Private commissioning sender; not a production subscription verifier. One caller-owned
 * scratch object per bounded worker; no concurrent access. No credentials or logs. */
typedef struct {
    char header[DD_HEADER_CAP+1];
    uint8_t response[DD_HEADER_CAP+DD_BODY_CAP+1];
} dd_exchange_scratch;
typedef struct {
    unsigned status;
    bool json;
    size_t body_offset,body_length;
} dd_exchange_result;
typedef struct {
    const char *host,*trusted_host,*path,*trusted_path;
    const char *id,*timestamp,*signature,*subscription;
    const uint8_t *body;
    size_t body_length;
} dd_signed_request;
/* -2 means temporarily unavailable; -1 means terminal failure; 0 read is EOF. */
typedef struct {
    void *context;
    int64_t (*now_us)(void *);
    void (*yield_tick)(void *);
    int (*write)(void *,const uint8_t *,size_t);
    int (*read)(void *,uint8_t *,size_t);
} dd_exchange_io;
bool dd_response_metadata(const uint8_t *,size_t,dd_exchange_result *);
/* Absolute monotonic deadline; caller must already own a verified TLS session.
 * Stops after a complete bounded length-framed response; no automatic retry. */
bool dd_signed_exchange(const dd_signed_request *,const dd_exchange_io *,int64_t,
                        dd_exchange_scratch *,dd_exchange_result *);
