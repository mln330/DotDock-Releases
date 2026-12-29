#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
/* Standalone prototype, not linked to the shipping firmware. Addresses are host-order. */
bool dd_public_ipv4(uint32_t address);
bool dd_select_pin(const uint32_t *answers, size_t count, bool non_v4_seen, uint32_t *pin);
bool dd_callback_hostname(const char *requested, const char *trusted_exact_host);
