#pragma once
#include "signed_exchange.h"
/* The DNS snapshot must be complete, current and independently validated by the owner-bound
 * control plane. This deliberately does not act as an arbitrary native resolver or proxy. 
 * IPv6 or unknown completeness must be refused. The deadline starts before DNS. */
bool dd_esp_signed_exchange(const dd_signed_request *,const uint32_t *answers,size_t count,
                            bool non_v4_seen,bool complete,int64_t deadline_us,
                            dd_exchange_scratch *,dd_exchange_result *);
