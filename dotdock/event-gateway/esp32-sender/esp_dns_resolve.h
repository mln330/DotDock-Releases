#pragma once
#include "esp_netif.h"
#include "esp_signed_exchange.h"
/* Resolve both complete A and AAAA answers through the caller's active station
 * interface and configured IPv4 DNS resolver; pin a validated IPv4 address.
 * Blocking task operation: caller supplies bounded 10s maximum monotonic deadline,
 * trusted hostname, scratch and result. No cache, retries or alternate resolver. */
bool dd_esp_resolve_exchange(esp_netif_t *station,const dd_signed_request *request,
                             int64_t deadline_us,dd_exchange_scratch *scratch,
                             dd_exchange_result *result);
