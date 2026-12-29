# Single-Site synthetic device commissioning candidate
This local Worker candidate tests one final internet-reachable Site, with
separate owner-only and device-key routes. It is not deployed. Do not change
the existing private DotDock Site's audience.

Routes:
- `/` and `/mcp`: require the platform-provided authenticated identity and
  exact owner binding. No anonymous owner routes; no arbitrary private
  record reads or external actions.
- `/device/request`: authenticated, nonce-bound fixed synthetic request A/B
  only. Returns an opaque ID; one pending request at a time.
- `/device/read`: authenticated per-device HMAC, nonce and UTC expiry. Returns
  only an encrypted bounded envelope.
- All other routes deny. A synthetic owner MCP tool claims the exact opaque
  request, then its separate reply tool updates the mailbox. Manual wake is
  used for commissioning; automatic genuine event subscription still needs
  verification. No arbitrary user speech, real account state or actions.

The only published content in this candidate is the two literal synthetic
ViewSpecs. Synthetic encryption and reader keys are independent; the ESP32
receives only these scoped test values via physical USB, never a user cookie,
account token or Site-wide service bearer. No LAN port-forwarding.

## Test sequence (approval required for Internet-facing site)
1. Run `node worker-fixture.mjs` locally. Also run the parent native crypto
   interop fixture. Never treat fixture-provided identity headers as verified
   real platform authentication.
2. Register a new private synthetic test Site, with owner-only ACL and short
   expiry. Bind D1 as DB; apply the included migration. Keep the old private
   Site untouched. Enable bootstrap only after independent owner ACL check.
   Use the actual genuine owner MCP identity binding once, not a guessed ID.
3. Disable bootstrap. Configure exact scoped hash and temporary synthetic
   keys on the server; approve any public audience change separately. Verify
   actual anonymous request, attempted spoofed provider headers, wrong owner,
   wrong key, replay, expiry and method/path denial. No real account state.
4. Once physical Heltec firmware is explicitly approved and flashed, join
   test Wi-Fi locally. Send the synthetic connection configuration through
   physical USB, obtain the device-originated exact request receipt, claim
   via the genuine owner's Dot tool, publish exact response and fetch it
   through actual ESP32 HTTPS and native decrypt/render. Observe changed
   pixels and memory/latency. Revoke/expire and clean up test state.
5. Only after the gates pass, implement owner-authorized real status and
   secure private pixel viewer (the existing HTTP LAN viewer cannot carry
   private account data). Automatic event wake and live voice are separate.

Environment names (no values in source): DD_MODE, DD_SCOPE, DD_ORIGIN,
DD_EXPIRES, DD_PRIVATE_BOOTSTRAP (private bootstrap only), DD_OWNER_HASH,
DD_BOX, DD_READ_KEY, DD_SYNTH_KEY. The test closes after at most one hour.

## Physical commissioning result (2026-12-24)
Two distinct physical ESP32-S3 requests originated over Wi-Fi HTTPS, were
claimed and answered by the authenticated owner's Dot (manual supervised
calls), and returned as authenticated AES-GCM payloads through this Site.
USB carried temporary synthetic setup/trigger only, never the dashboard.
Native LVGL rendered 153,600 virtual pixels per reply in 299/298 ms;
minimum internal heap was 152,908 bytes on the 8 MB-flash test board without
PSRAM. Both native plaintext digests matched the exact expected JSON, and
the LAN viewer independently returned different pixel-frame hashes. The
second sequence replay was rejected and its frame remained unchanged.
Anonymous/fabricated-identity and wrong-device HTTP requests were denied.
These results do not prove a legitimate identity header cannot be spoofed;
production authorization remains gated on verified platform identity. The
public synthetic endpoint was returned to owner-only and test keys revoked.
No private account data or arbitrary user voice was used.

## QR pairing server primitives (not deployed or routed)
`pairing-crypto.mjs` implements Worker-compatible P-256 ECDH and HKDF that
interoperate with the offline device reference. An authenticated owner scan
creates an ephemeral response; a short matching code binds both keys,
owner scope, pair ID and expiry. Physical device confirmation is a separate
HMAC proof under the derived reader key. Both are mandatory. A separately
configured server-only wrapping key encrypts pending and active registration
secrets; never return them from an HTTP endpoint or log them.
`pairing-store.mjs` uses D1-shaped SQL CAS for one pending offer per owner,
atomic activation only after both confirmations, one-shot owner attempt,
expiry, device cap and owner-bound revocation. `drizzle/0001_pairing.sql`
is additive. `activeForDevice` is strictly internal: its result is key
material for checking authenticated device requests, never a response body.
The Site is a trusted participant; it can decrypt the data it processes.

Run both `node pairing-crypto-fixture.mjs` and
`node pairing-store-fixture.mjs` from this directory. The latter uses actual
SQLite with the D1 binding shape and verifies race rejection, encryption at
rest, cross-owner rejection, and revocation. These are not proof of live
D1 or physical QR enrollment. Before exposure: owner-authenticated routes,
same-origin/CSRF protection, rate and body bounds, no public identity claims,
physical native QR/SAS, network TLS, protected device key persistence,
revocation and replay state across reboot; then live synthetic commissioning
and independent attack tests. Preserve the existing private Site throughout.

### Synthetic pairing route adapter
`worker.mjs` now exposes the pairing tool catalog and three device enrollment
routes only when both the existing short-lived synthetic mode and
`DD_PAIR_MODE=synthetic` with an independent secret `DD_PAIR_WRAP` are set.
Default deployment remains off. Owner MCP calls create an offer from the
actual device QR, return a compare code, explicitly confirm only after the
owner compares it, and revoke. Public device endpoints return only the
public ECDH transcript, accept the device confirmation HMAC, and report
active state after a separate keyed phase proof. They make no model calls.
The public transcript is cleared at activation/revocation, and no key or SAS
is returned from a device route. `0002_pairing_response.sql` is additive.
Run `node pairing-routes-fixture.mjs` for the full Worker/D1-shaped route
checks, in addition to both earlier pairing fixtures and `worker-fixture.mjs`.
Do not publish these routes until real provider identity, rate limits and
native pairing are verified. The paired identity is not yet connected to the
synthetic dashboard transport or actual voice. When packaging a new Worker,
include `pairing-routes.mjs`, `pairing-store.mjs`, and `pairing-crypto.mjs`
next to `dist/server/index.js` (or bundle the entry and imports), and all
three SQL migrations. The last deployed synthetic build predates these
imports and remains private/disabled.

### Native pairing crypto candidate
`../native-pairing.cpp` uses ESP-IDF PSA P-256 volatile key generation and
ECDH, HKDF-SHA256, and HMAC. Native transcript and separate reader, writer,
status and compare-code derivations match a deterministic public Node vector;
QA firmware includes a boot self-test for the vector and real volatile ECDH
key generation. No private key export, no confirmed-code proof before explicit
physical confirmation, and no production account credentials. Verified full
ESP32-S3 IDF 6.0.3 link: 1,649,264 bytes, 59% app-slot free. The new boot test
has not been run on actual hardware. Keep the previously verified native
round-trip firmware installed until new pairing UI/client integration is ready
and the owner approves another app flash. The native enrollment UI, network
poll/confirm and persistent credential storage are not yet wired.

### Headless native enrollment transport (synthetic QA)
The `PairingClient` uses the same verified ESP-IDF HTTPS/TLS client and
bounded response buffer, generates its own ephemeral key, polls no more than
once per two seconds within the 120-second offer lifetime, and never sends
confirmation until the displayed compare code is explicitly supplied. If a
confirmation response is lost, it asks for authenticated active state rather
than replaying the one-time proof. Cancel/expiry clears the local volatile
keys. No key gets exported to USB, browser or log.
`firmware/headless/pairing-qa-cli.py` exercises begin/poll/confirm/cancel on a
physical headless board when the new QA image and synthetic Site have been
approved and activated. The QR offer is public JSON returned over USB in
this bench version; the native framebuffer shows a compare card and state.
Use the owner Dot tools for owner-side confirmation only after the human
has compared the two codes. The actual touchscreen QR and confirm-button
flow is still separate; the USB action is only a commissioning trigger.
The active state does not yet authorize the old fixed-key dashboard endpoint.

Host state-machine test (explicit mock crypto and transport) is
`bash dotdock/device-mailbox/run-pairing-host-fixture.sh`, which uses the
resolved ArduinoJson headers. Also run the Python QA command fixture,
existing C++ USB frame fixture, and Worker route fixture. The mock host
fixture is not a native cryptographic or network test.

ESP-IDF 6.0.3 full native ESP32-S3 link of this headless enrollment client
passed: application 1,657,568 bytes (59% slot free). The deterministic crypto
self-check and new physical USB enrollment path are compiled, not yet flashed
or live tested. The host state-machine, Python QA CLI and USB framing tests
passed, as did the existing Worker route fixture.

### Paired synthetic transport
When `DD_PAIR_MODE=synthetic` is explicitly enabled, the Worker exposes only
paired enrollment and paired mailbox tools: the old fixed-key test is not
available, and no legacy reader/status key is needed. Every native request
and fetch uses the device-derived reader key; authenticated owner claim/reply
uses exact active box + request ID. The Worker checks active owner scope
again atomically for nonce insertion, request changes, mailbox write and
read. Revoked/cross-box credentials fail; only the fixed synthetic samples
are permitted. The encrypted view ID binds the exact device request ID;
the device refuses a mismatched view ID or any sequence except the next one.
The QA serial `request` and `read` commands never send credentials; the device
uses derived RAM-only keys internally. `read` requires a correlated native
frame ACK and metrics. No real account data, no automatic Dot wake, no voice.

A deterministic single-file Worker is built via
`node build-single-site.mjs /path/to/dist/server/index.js`; the closed module
graph fails on unexpected imports/exports. `DD_BUNDLED_WORKER=file:///...`
can run all three full Worker fixtures against that exact bundled file.
With the independent wrapping secret and short-lived synthetic mode off,
all routes remain denied by default. The public URL is not to be enabled
until the owner identity is revalidated, bounded synthetic commissioning is
approved and cleanup is scheduled. Physical pairing and paired mailbox tests
remain pending a fresh app-only flash approval and Wi-Fi setup.


### Paired event outbox (local, default-off)
The actual physical five-minute pairing test passed two independent encrypted
round trips on Heltec ESP32-S3; 298 and 304 ms native rendering, distinct
frame hashes and exact plaintext checks. Duplicate reads and new requests
after revocation were denied. The live candidate was restored private and disabled.

The next increment is a transactional paired event outbox
(`drizzle/0003_paired_event_outbox.sql`, `paired-event-outbox.mjs`).
The default manual synthetic request path is unchanged. Event mode
`DD_PAIR_EVENT_MODE=synthetic_one_request` requires an already verified,
unexpired arm for that exact owner, scope and active box. Queue insertion,
request acceptance and arm consumption are one D1 batch; one arm yields at
most one exact request/event. No owner credentials or arbitrary prompt
are stored in the event. This is not yet a functioning automatic wake:
the genuine subscribe verification, narrowly scoped signed event dispatcher
and delivery claim/revocation gates must be transferred from the previous
owner-private one-request test. Do not configure event mode or publish this
code until those gates are implemented and tested. The fixture creates
arm rows directly in in-memory SQLite only, exercises no external callbacks,
and tests missing/expired/future/wrong owner, concurrent submissions,
duplicate outbox rollback and revoke-before-insert.

### Signed event coordinator and native sender (synthetic-only candidate)
The one-shot owner event catalog, subscribe/unsubscribe, authenticated scoped
helper pull/receipt, encrypted callback job coordinator and exact event claim
guards are wired into the local Worker. Event mode is default-off and requires
an exact active box, separate wrapping key, and explicit <=120-second event
expiry. Two commissioning sender modes are supported: a separate short-lived
trusted QA helper key, or a domain-separated key derived from the paired
reader (`paired_device_qa`). No device receives the provider signing secret
or the account token. Verification echo is accepted only in this explicit
synthetic commissioning context; a bare device receipt does not constitute
production trust or independent proof of a provider TLS response.
The native headless app now compiles the bounded job validator, complete
A/AAAA DNS resolver, pinned TLS sender, and paired event pump; the USB
`event` command exercises that real device path once per call. No recurring
model call, additional LAN listener, or automatic retry. Physical use still
requires the paired test authorization and a real live signed callback.
The Node/C++ fixture accepts actual Worker-format signed job envelopes and
produces a signed synthetic response; the in-memory SQLite Worker test then
checks the exact event, encrypted dashboard, and revocation. These tests
are not a real provider wake or microphone recording.

### Unattended physical callback QA harness

`dotdock/event-gateway/paired-physical-event-qa-cli.mjs` consumes one bounded
non-echoed stdin pipe with an explicitly separate, short-lived synthetic
fixture identity (never an owner/account device identity). It awaits a
genuine verified provider subscription, originates the fixed request on the
actual USB-connected ESP32, delivers the signed provider event, and waits
for the actual Dot handler to publish. The harness cannot claim or publish
a response itself. Only then does the board fetch, decrypt and render;
the harness independently checks the expected exact request-linked view
digest, sequence and native virtual pixel receipt. It never reflashes,
re-pairs or resets hardware. Mock tests exercise timeout, wrong box,
unexpected identity mode, failed provider event, wrong render digest, and
no fallback. The genuine live provider + board run remains an acceptance
gate; these fixtures alone are not evidence of automatic Dot handling.

### Optional owner-phone QR onboarding (synthetic-only candidate)

The appliance pairing QA profile now renders a compact public QR URL:
`https://<commissioning-site>/pair#dd1=<118-character-base64url-public-offer>`.
The fragment contains a version byte, public pairing ID, P-256 public key and
UTC expiry; no secrets or account token. The authenticated same-origin owner
page at `/pair` is separately gated by `DD_PAIR_OWNER_WEB_QA=synthetic`
and cannot be enabled in event mode. It never auto-confirms. The owner taps
Start, compares the six digits and confirms explicitly on both devices.
Cancel/revoke on the phone erases the server-wrapped keys. Cancel on the
device immediately discards its local volatile keys; the owner still needs
to revoke any active test registration through the authenticated page/tool.
No real account data, persistent pairing, or voice is provisioned. Do not
enable in public or ship until platform identity-header provenance, actual
phone QR scan and actual touchscreen/network acceptance are verified.

Build only the explicit QA image with `DOTDOCK_APPLIANCE_WIFI=ON`,
`DOTDOCK_CURRENT_RENDERER=ON`, `DOTDOCK_APPLIANCE_PAIRING_QA=ON`,
`DOTDOCK_PAIRING_QA_ORIGIN=https://<exact-commissioning-host>.chatgpt.site`
for the lcdwiki_es3c35p target. It uses the existing native scoped
P-256/TLS mailbox client on a separate worker task. No incoming server,
account token, microphone or external action. Default appliance builds keep
this action disabled. Tests use offline fixture identity, local SQLite and
host LVGL; build a disposable non-live origin for compile checks.

### Separate private event catalog discovery

To avoid consuming the entire 120-second live event window waiting for the
connected plugin tool catalog to refresh, the separate
`DD_PAIR_EVENT_CATALOG_ONLY=synthetic_discovery` gate advertises only the
fixed synthetic event in authenticated owner MCP discovery/list. Keep the
Site owner-private during catalog staging. It never accepts subscribe,
unsubscribe, helper requests or live events without the independently
validated one-shot event configuration. No database access occurs on
catalog-only calls. Remove this flag during cleanup with all other test
configuration. The real provider must discover the event before opening
the short synthetic-only live window; do not widen that window to hide
catalog refresh delays. Fixture tests cover disabled/default, wrong owner,
anonymous access, expiration, subscribe and both helper route denials.
