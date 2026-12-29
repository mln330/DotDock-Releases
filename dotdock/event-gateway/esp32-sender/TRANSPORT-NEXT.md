# Offline HTTP framing increment — based on fd19c4048f68b4962254317cc54b806ab9afc4e8

Prototype only. Recovered the five existing source files from the user's
verified Windows checkout after the cloud scratch workspace disappeared.
The existing pinned-peer fixture passed again. New host C fixture verifies
strict exact trusted host/path, bounded POST framing, no redirection,
explicit bounded response framing, truncation, and ambiguity rejection.
No external network or credentials used. Existing TLS code unchanged.
The request header format intentionally omits event signing headers: do NOT
send it to the real provider. Actual provider header allowlist, challenge
schema, framing compatibility (including supported chunked responses if
required), signed bytes, owner binding, deadlines, and native connection
integration must be verified before activation. A strict parser that rejects
legitimate provider variants is acceptable for offline safety, not a final
functional integration. Header and response payload are confidential; no
logs or arbitrary callback targets.

Run:
```
cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=undefined pinned_peer.c http_bounds.c http_bounds_fixture.c -o /tmp/dd-http-fixture
/tmp/dd-http-fixture
```

Expected: seven request cases, three accepted and seventeen rejected
responses, and all valid response prefixes refused. No ESP-IDF build or
physical tests on this increment. Cloud checkout and SDK are currently absent;
the original commit remains preserved on Windows and private GitHub.

## Signed envelope frame (December 23)
The original unsigned fixture stays intentionally non-production. Added a
separate `dd_make_signed_post` that accepts the exact four precomputed
Standard Webhooks headers from the trusted Site signer. It rejects malformed
IDs, timestamps, signatures, subscription IDs, and header injection; the
device never obtains the signing secret. The cross-language fixture invokes
the existing exact Node signer using only a synthetic key, passes its header
values through the compiled C formatter, and independently checks the HMAC
of the exact request body for both verification and opaque request events.
Still not a complete connection: the native DNS/HTTP sender, trust-bound
verification, response content-type and challenge JSON check, full deadline,
actual TLS handshake, physical ESP32 and platform callback remain unproven.
No actual provider callback was invoked.

```
cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=undefined pinned_peer.c http_bounds.c signed_frame_fixture.c -o /tmp/dd-signed
/tmp/dd-signed
cc -std=gnu17 -Wall -Wextra -Werror -fsanitize=undefined pinned_peer.c http_bounds.c signed_frame_test_cli.c -o /tmp/dd-signed-cli
node signed_frame_node_fixture.mjs /tmp/dd-signed-cli
```

## Native signed HTTPS exchange (standalone commissioning prototype)

The new `dd_esp_signed_exchange` links the exact signed POST formatter to nonblocking
ESP-TLS, verifies the connected port and numeric public peer, then streams the header
and opaque body with partial-write handling. A caller-owned 10,242-byte scratch
buffer bounds the entire request/response; a single monotonic deadline (at most ten
seconds from entry, originally established before DNS) is checked before and after
each TLS step and I/O. A one-tick yield avoids a tight retry loop. This is not
a hard real-time guarantee for SDK cryptographic operations or scheduler delays;
late operations never authorize the next I/O step. A response returns the exact
2xx status, bounded body offset/length, and JSON media-type flag. That flag is
not proof that the response is valid JSON or the genuine verification challenge.
The peer's close-delimited, chunked, compressed, ambiguous-length, redirect, and
duplicate Content-Type responses fail closed. No automatic retries.

Host fixture:
```sh
cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=undefined -g \
  pinned_peer.c http_bounds.c signed_exchange.c signed_exchange_fixture.c \
  -o /tmp/dd-signed-exchange-fixture
/tmp/dd-signed-exchange-fixture
```
64 read fragmentation patterns, exact signed request bytes, 204 and JSON/media-type
cases, malformed frames, pre-expired deadline, write error and independent write/read
stall deadlines pass. Actual ESP-IDF v6.0.3 ESP32-S3 standalone link includes new
native sender, timer and TLS; this fixture intentionally refuses the invalid
synthetic destination and must never be flashed.

Native DNS remains an explicit gate: exact SDK's `lwip_getaddrinfo` returns a
bounded list capped by `DNS_MAX_HOST_IP`; AF_UNSPEC prefers IPv4 and does not
establish complete A plus AAAA results, and EAI_FAIL conflates no record and lookup
failure. Do not set `complete=true` based on that API alone. A proper bounded
resolver must preserve a complete snapshot and reject truncation, unsafe or mixed
addresses, lookup failure, and deadline expiry before supplying the pin. No native
DNS resolver is implemented in this milestone. The current prototype requires a
trusted, complete, current snapshot from the owner-bound control plane; hard gate
until a real source exists. Do not connect to arbitrary hosts or trust a fabricated
device receipt. The provider's real signed challenge, authenticated owner binding,
platform verification and exact device claim/ack remain mandatory; no live
callback or production voice enablement has occurred.

### Complete DNS answer gate (Dec 23 follow-up)
The link-only ESP32-S3 target now includes a bounded IPv4 UDP query through the
active station's configured resolver, explicitly requesting A and AAAA. Both
complete matching responses must pass the native DNS parser; truncated,
malformed, unrelated, non-public or missing family answers fail closed. The
resolver may be a home router. Only a validated IPv4 address is dialed, with
the exact callback hostname for TLS certificate verification. No DNS fallback,
retry, cache, public inbound listener, or callback credentials are added.
The parser has fixed-size buffers and bounded compression/CNAME traversal.
The network operation is intended for a reserved worker stack (at least 12 KiB
to start; measure actual high-water mark before release), not the LVGL task.
This is a compile/link and host-fixture milestone, not a real device DNS test.
The current relay proof still uses the trusted native helper, and actual
device Wi-Fi, heap, TLS, and callback handling require physical tests.
