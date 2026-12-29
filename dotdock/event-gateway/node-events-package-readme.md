# DotDock owner-managed automatic wake: offline portable registry candidate
This package contains a portable Node 24+ module set, not a deployed service or a generic callback proxy. No real account, callback, DNS, HTTPS traffic, credentials or spending took place. The previously commissioned supervised browser continues to be manual/supervised; do not describe this candidate as durable automatic wake.
## Files and test
- node-callback-offline.mjs: strict pinned HTTPS, exact Standard Webhooks HMAC envelope, signed challenge.
- node-callback-fixture.mjs: fake resolver and fake HTTPS only, negative DNS/private/redirect/oversize/expiry/revocation, stable event ID.
- node-events-registry.mjs: Node DatabaseSync SQLite durable one-owner/scope registry and outbox. Owner-supplied 32-byte key derives separate AEAD/HMAC-tag keys via HKDF; callback URL+secret encrypted AES-256-GCM, AAD owner/scope/subscription/generation. No plaintext rows or debug logs. SQLite key must be provided via secret manager/trusted local process, never chat, repo or device.
- node-events-registry-fixture.mjs: fake owner auth capability and request-store callback, fake DNS/HTTPS only, tests authorization, signed challenge, encrypted DB, refresh/restart on same DB, deterministic subscription/event IDs, opaque request ID, dedup, retry, cancel/revoke/rate/expiry/cleanup.
- node-events-mcp-adapter.mjs: bounded JSON-RPC method adapter for server/discover, initialize, events/list/subscribe/unsubscribe; owner authentication on all methods through trusted runtime ctx; no HTTP listener or direct raw header trust; no general tools/actions.
Place these in a local review directory. Run node node-callback-fixture.mjs and node node-events-registry-fixture.mjs with Node 24+ SQLite support. During this turn both passed in the attached read-only executor using in-memory data URLs and the exact note bytes; no filesystem/database persistence or network; also tested MCP catalog, owner denial, metadata ignored, unsupported method rejected with a synthetic registry.
## Scope and persistence
One exact authorized owner hash + scope, one current subscription, exact fixed request-ready event and scope filter, one callback hostname from independently approved host allowlist. The subscription callback and signing key only come from the genuine authenticated provider subscription, never device/browser text. Actual host allowlist unknown until a real authorized platform capability is observed. IPv4-only transport rejects any mixed/nonpublic/IPv6 resolution; pin exact validated A address using Node HTTPS lookup, original SNI and TLS certificate verification, no proxy/pool/redirect. IPv6 support deliberately blocked pending IANA-range validation.
Persistent registry accepts same verified secret refresh as same generation, caps granted TTL at 10 min. New secret invalidates previous generation and undelivered outbox then requires fresh verification; no dual-secret overlap implementation as recommended by MCP docs, so rotation/refresh behavior needs hosted compatibility testing. Unsubscribe idempotently revokes and clears cipher. Durable enqueue requires authoritative pending owner-submitted request check and exact scope; event contains only opaque request ID. One event per request globally in scope, even across generation. Retry stable event ID, fresh signature time, 2xx delivered, 410 revoke, 413 terminal, 429/5xx or bounded transient network errors exponential backoff max 3 attempts. Lease token CAS, one in flight, 15s max; session/generation/lease/pending owner access rechecked before connection. Already transmitted event cannot be recalled. Cancel kills undelivered work; no implicit replay after outage. Fixed durable 3 verify/10 enqueue/30 dispatch per 10min buckets; provider ingress/WAF still needed. Expired/revoked keys erased, metadata rows pruned after retention; SQLite/WAL/backups/log deletion not guaranteed.
## Integration and actual hosting blockers
1. Genuine ChatGPT plugin MCP Events capability and eligible Dot task required. Owner explicitly creates a standing event-triggered task for public read-only answers; event/request text never general authority, no connected apps or side effects. Verify genuine events/list and authenticated events/subscribe in owner-only plugin, no forged identity, raw headers/body must never become trusted ctx. Existing generic relay request storage/claim/public scope remains independently enforced.
2. Hook enqueue to authoritative owner-approved request insertion using atomic same-store transaction or durable bridge/outbox with idempotency; this package accepts verified request-store adapter, not generic HTTP body. Actual cross-service bridge is not implemented. Cancellation and authorization revocation must propagate immediately; owner-approved request store remains source of truth. Host polling worker calls dispatch via trusted internal schedule/queue only, not public arbitrary-URL endpoint.
3. Local SQLite DatabaseSync is durable on a persistent local disk, but ephemeral per-instance serverless storage is not durable or cross-instance atomic. Azure Functions Node runtime + managed durable transactional store (e.g., Azure SQL/PostgreSQL with transaction and unique constraints) or AWS Lambda Node runtime + equivalent persistent SQL/store/KMS are viable categories, not deployed or tested. Implement transaction/CAS equivalent across workers; never emulate BEGIN with nontransactional reads/writes. Owner-managed always-on Node host with persistent volume is another option if acceptable. Actual account, IAM, deployment, costs and secrets require separate explicit provisioning; no owner-hosted server assumed. Node runtime needs confirmed DNS-at-connect/TLS pin behavior with trusted synthetic endpoint and no transparent proxy; actual provider callback host/IPv6 behavior unverified.
4. Verify owner auth, subscription lifecycle, repeated refresh/rotation, cross-process crash/lease recovery, rate limiter, signed challenge, unsubscribe/revoke/expiry cleanup + alerts, no user data in event, no retries after cancellation, actual provider 2xx and Dot wakes on opaque event. 2xx only confirms delivery acceptance, not Dot processing; verify genuine claim/public reply/native ACK separately. Keep automatic capability disabled until all pass.
Official docs: https://developers.openai.com/plugins/build/mcp-events , https://nodejs.org/api/https.html , https://learn.microsoft.com/en-us/azure/azure-functions/functions-reference-node , https://docs.aws.amazon.com/lambda/latest/dg/lambda-nodejs.html . No live action.

## V25 integration note
The event catalog has no caller-provided scope filter; the verified server-side binding supplies the scope. Exact legacy scope arguments are accepted only when they match. The integrated fixture uses the actual SQLite-backed request worker as its pending-request authority, and the callback carries only the immutable request ID. Event tasks must claim that ID explicitly, never fall back to the newest request. This remains simulated callback testing, not production hosting or owner pairing.

### Full normal emulator path, local test only

Run from the repository root (`Node 24`, exact committed browser/dist assets):
```sh
node dotdock/event-gateway/browser-event-e2e-node.mjs
```
This runs the normal lab native Ask/Stop handlers, compiled LVGL WASM, exact
same-origin transport, actual generated Worker over loopback HTTP, SQL-backed
request lifecycle and the encrypted event registry. The callback and response
generator deliberately simulate the platform, not a model. The event carries
only the exact opaque request ID. The test checks no submission before Stop,
one exact claim, removal of transcript after claim, native view acceptance,
one acknowledgement and deletion of the returned view. Local latency excludes
speech, genuine webhook/model and hardware time.

The companion `browser-event-e2e.py` is a Chromium/Playwright test of the same
fixture with a fake browser capture device and synthetic recognition output.
It refuses all routes outside the synthetic origin. Run in an isolated test
browser with Playwright Chromium installed, or set `DOTDOCK_TEST_CHROMIUM`
to an installed Chromium executable. It does not use an existing user profile.
The local fixture is never a deployment or authentication design. It must not
be reachable externally, use a real principal, or accept real request data.
