# Native optional idle transport, isolated candidate

Base: compositor commit ea8692c; patch only changes existing durable native
transport/runtime/appliance, not rendering hooks. It also applies to subsequent
compositor parser/clock improvements. No firmware flash, signing, Site calls,
real accounts, actual owner grant or data activation performed.

The optional POST is only to the already configured and paired exact HTTPS
origin and fixed /durable/device/idle/read route. No new listener, configuration
host, wake event, credentials or model call. Use existing verified TLS and
protected Link keys. Request exact HMAC proof plus fresh nonce and shared
persisted sequence floor. Response verifies exact nonce-specific HMAC over
SHA256(wire), paired origin/owner/box, canonical authenticated metadata,
revision/grant shape (not nonexistent persisted grant IDs), strictly increasing
sequence, trusted time, bounded expiry and ciphertext. Derive AES key via
RFC5869 HKDF-SHA256 (empty salt, fixed info) using existing PSA HMAC; decrypt with
existing PSA AES-GCM. Entire plaintext passes actual native IdleFeed parser
with both local scope bits before shared protected sequence commit; failed
parse/commit clears and never reaches UI. No persistence of plaintext.
Only after durable commit, UI thread rechecks actual current presentation
mask, secure linked panel and trusted expiry and calls apply_idle_snapshot.

Cadence: ordinary dashboard/voice operations retain priority; never start an
idle request if an actual capture or voice request is already active. Check
current local category bits32/64 on UI thread at most every 5s when due; no
network when both are off. Every attempt reserves at least 10 min monotonic
interval; denial, invalid response and transient failures back off
10/20/40/60 min, valid data/empty resets failures. Existing status route
continues independently, and an old/missing gateway route clears optional
cache and backs off. Optional route has its own ephemeral asynchronous TLS handle, 3s socket
timeout and absolute elapsed acceptance budget at every callback, nonblocking
continuation and final check. Ordinary persistent TLS/voice keeps its existing
8s socket / 15s elapsed budget. If capture/voice intent/unlink begins, the
optional request stops between nonblocking steps or in the event callback; at
a connected event that exceeds budget/cancel, only the optional socket is shut
down on the network task (no cross-thread handle cleanup). No retry and no
new optional read begins while voice is active. DNS/TLS/internal synchronous
connect stages can still block until their underlying timeout, and no hard
3s wall-time guarantee is claimed until physical testing. Empty, denied or invalid clears immediately,
trusted clock loss clears, local unlink/relink/category-off clears via existing
UI hooks. Transient network error does not extend existing absolute expiry.
Existing compositor maintains independent monotonic expiry.

Tests: independent fixed Node HKDF/HMAC/GCM vector and host OpenSSL decrypt
through actual native protocol parser, actual IdleFeed schema guard, fake
protected NVS commit-before-output and failure path, nonce/paired identity/
revision/TTL, replay/restore, tampered bytes, invalid schema/extra fields,
denial/empty/transient, clock and pending voice guard, monotonic cadence, simulated trickling deadline/cancel and unchanged ordinary budget.
No physical acceptance or full link from this subtask; target TU evidence
reported separately to integrating agent.
