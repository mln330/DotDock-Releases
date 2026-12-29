# Owner-controlled temporary callback sender (offline-tested)
This is an integration seam for a deliberately trusted local commissioning helper, not a production deployment, browser proxy, or device trust bypass.
Use one independently approved exact callback host, 32-byte ephemeral pairing key and owner hash + scope. The Site retains subscription signing secret, signs the exact challenge/event once, and gives helper only opaque body/headers/target, HMAC-bound single-use job identity and <=10s expiry. Helper explicitly resolves A and AAAA, accepts only ENODATA as negative, rejects mixed/private answers and pins public IPv4, retains original TLS SNI/hostname, and checks authorized connection peer before writing application bytes. No redirect, no compression, no arbitrary body/headers, only existing DotDock verification and request event schemas. Receipt must match owner/scope/job nonce/expiry and HMAC. Existing registry verifies actual challenge constant-time. Integrity is not attestation: a compromised paired helper can forge its own receipt because it knows the pairing key and sees challenge. Therefore never use a browser, arbitrary network client, or untrusted user-supplied hardware as verification oracle. Temporary trusted owner-controlled local process only, and only if its paired transport and access restrictions are independently established. No callback secret, account token or transcript passes to helper.
The caller must implement actual authenticated transport with durable job dispatch, single-owner enrollment/revocation, expiry/cleanup, independently verified genuine provider callback host and bounded supervised platform event. Current Site has no deployed route or such enrollment. No real platform challenge, DNS request, TLS, HTTP, callback or Dot wake occurred in fixture.
Run: `node dotdock/event-gateway/trusted-commissioning-fixture.mjs`.

## Worker-side integration (verification only)
`browser/unified-lab/commission-worker.mjs` and `0006_commission_jobs.sql` implement one ephemeral encrypted D1 queue, authenticated HMAC proof for each pull/receipt, one claimant CAS, replay denial, exact receipt verification, expiry and deletion in finally. The source wrapper routes only /api/commission/pull and /api/commission/receipt, POST, trusted Sites owner identity plus pairing proof. Browser-origin requests are refused. Configuration remains disabled unless DD_COMMISSION_MODE=enabled, DD_COMMISSION_VERIFY_ONLY=enabled, DD_COMMISSION_SCOPE (32 hex), DD_COMMISSION_OWNER_HASH (64 hex, existing ownerHash(scope,principal) exact), DD_COMMISSION_KEY_HEX (ephemeral secret 32 bytes hex, not account token), DD_COMMISSION_EXPIRES_MS (absolute, at most 10 min), DD_COMMISSION_CALLBACK_HOST (independently approved exact hostname). The challenge deadline is <=9.5s. Successful echo records verification time/elapsed only; the subscribe method ALWAYS refuses activation with -32015. This is important: a verified transport alone does not establish active subscription/outbox.
`pollTrustedHelper` runs for <=60 seconds, polls <=240 times (250ms spacing when empty), sends exactly one allowed job and result via an injected *already owner-authorized* scoped HTTP transport; it cannot obtain Site authentication, and no Site-wide bearer or account credentials are allowed. A private Site ACL must admit that helper through supported scoped auth independently. No such binding is currently verified. A managed Sites private HTTP binding to a preapproved exact trusted helper operation would be preferable to polling, but no registration action is available in the present tool set. Do not expose a public proxy, publish the Site, fake platform identity headers, or use a Site-wide bypass bearer on the ESP32.
The standalone minimal hostname-only probe patch must remain separate from this verifier and does not grant trust in the observed hostname. First perform a single genuine authenticated subscription attempt with verified owner and deliberate timed scope; observe only hostname, never path/query/secret, then clear and disable. Independently confirm callback host from trusted platform provenance; if impossible, stop. Use no arbitrary or user-supplied target. Only after independently verifying trusted sender ingress and secure TLS/DNS pinning, run a supervised genuine challenge; read the verification proof through the owner-only explicit tool before disabling and cleaning up. After that implement/verify durable active registry, exact outbox/claim/ACK, subscription event identity and actual Dot wake with one real request. No current patch activates subscription, exposes production voice, or proves hardware.
Tests: `node browser/unified-lab/commission-worker-fixture.mjs` and `node dotdock/event-gateway/trusted-commissioning-fixture.mjs`. Both use simulated DNS/TLS endpoint; the Worker fixture uses real SQLite plus WebCrypto and actual Node helper receipt. A harmless actual public-domain DNS probe from cloud executor returned ECONNREFUSED on both A and AAAA; no bypass attempted. Direct cloud callback cannot be claimed from these fixtures.

### Observed provider dual-stack acceptance, no IPv6 socket
The genuine hostname-only probe observed `connectors.api.openai.com` under the authenticated platform subscription attempt. Trusted sender now validates all explicit A + AAAA answers and only dials a validated IPv4 pin. Conservative IPv6 classifier accepts global-unicast 2000::/3 only, denies IETF protocol assignment 2001::/23, documentation 2001:db8::/32 and 3fff::/20, 6to4 2002::/16, and withdrawn 3ffe::/16; malformed, IPv4 mapped/dotted forms and zone IDs denied. Sources: https://www.iana.org/assignments/iana-ipv6-special-registry and https://www.iana.org/assignments/ipv6-unicast-address-assignments, OpenAI MCP Events callback verification. The observed 2a06:98c1:310b::ac40:9548 and 2a06:98c1:3103::6812:26b8 pass synthetic classification alongside both observed IPv4 addresses. No actual callback sent in tests. The CLI uses a non-echoing TTY line, consumes one newline without waiting for EOF, zeros read buffers, and emits only safe state/error.

### Physical headless QA renderer (optional, not production)
The supervised one-request QA helper can select `mode:"qa_device_one_request"`
and `usbPort:"COM7"` (the actual identified port, not a guess). All other
owner-bound short-lived Site configuration remains the same as the synthetic
QA activation. The paired Site-only credentials stay in helper RAM; the
child process receives only canonical public ViewSpec bytes and an opaque
request ID. The helper invokes the headless project's USB bench client with
a bounded deadline, avoids shell expansion, and acknowledges the Site view
only after the actual board reports the exact request ID, exact view digest
and full virtual 320 × 480 pixel coverage. There is no host-WASM fallback,
automatic retry, flash command, device credential, or LAN/WAN listener in
this adapter. The exact installed pyserial must be available on Python's
trusted module path. No board was connected when the host receipt-gate
fixture was run.

This path proves the physical device's USB request/render/ack handoff once
the board is connected and accepted; it does not test the physical LCD,
microphone, speaker, or standalone Wi-Fi pairing.

For the explicitly offline **physical ES3C35P panel** bench, choose
`mode:"qa_panel_one_request"` with the actual native USB-Serial-JTAG port.
This is different from a headless/virtual board receipt. The local child
must return a matching request ID/digest and a full 320×480 native LVGL
RGB888 snapshot SHA-256. The helper does not accept a virtual receipt for
the panel profile or fall back to the browser. Neither receipt establishes
physical panel readback; inspect the real LCD. No Site bearer or account
credential is passed to the board. The image is deliberately radio-off
and unpaired. See the [physical USB bench](../../docs/DOTDOCK-PHYSICAL-USB-BENCH.md).
