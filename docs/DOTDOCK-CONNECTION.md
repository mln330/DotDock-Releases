# Owner connection and data boundaries

DotDock is an experimental display companion. It must work for a new owner without borrowing another person's identity or credentials. Display name, theme, avatar and transport authorization are independent. A device that changes its display name does *not* change its account.

## What exists today

```mermaid
flowchart LR
  D[Owner's Dot] -->|Curated status snapshot, explicit publish| S[Owner-private Site / MCP]
  S -->|Encrypted latest snapshot with expiry| DB[(Private database)]
  B[Owner-authenticated browser lab] -->|Same-origin status GET, no model call| S
  B -->|Validated view and native touch| R[Compiled C++ LVGL renderer]
  B -.->|Supervised time-limited transcript only| V[Separate voice commissioning scope]
  V -.->|Claim / bounded response / acknowledge| D
  E[Physical ESP32] -.->|Device pairing and authorized transport not released| S
```

- Status publication can include curated active work, blockers, reminders, actions, reports and a named allowance reading. The server encrypts one owner-bound snapshot with AES-GCM and enforces expiry and validation. A read-only receipt returns digest/counts/timestamps, not item contents.
- The browser checks its own authenticated, same-origin status endpoint every 30 seconds while visible. This is not a model invocation. Snapshot producers must **not** trigger the model on every device refresh. The development deployment used occasional model-assisted publication as a temporary test; event-driven publication on meaningful change remains an engineering goal. No claim of a general automatic activity-change subscription.
- The retained read-only status snapshot contract uses six required root fields: `version:1`, `work`, `reminders`, `actions`, `reports`, `usage`. Unavailable categories are null rather than fabricated. Lists ≤12; UTF-8 bounds and canonical 6,800-byte size cap; retention ≤9,000 seconds. A stale/missing/hidden/unavailable snapshot clears from the browser. See [validator](../browser/unified-lab/status-worker.mjs).
- Browser microphone rehearsal and an explicitly owner-supervised live voice window are distinct modes. The latter has a hard ≤120-second scope; in that mode only public non-sensitive questions are allowed and the transcript goes to a private relay. It was exercised in the browser, not on the physical board. By default no independent live voice wake is active.
- Bounded decision contract exists as an offline reference (owner, item ID, choice, revision, expiry and idempotence). Production secure return transport is not connected in this baseline. A button must not report a decision as completed merely because it was tapped.
- v1/v2 ViewSpec supports generic layouts for unfamiliar data, with local icons, charts, metrics, comparisons, rows and detail. v3 calculator is a bounded local preview; do not submit v3 to a relay that does not validate it. No received HTML, script, remote Lua, URLs, arbitrary styles, shell commands or hardware controls.

## Per-owner bootstrap plan

The existing private deployment is not a reusable public service. A different owner must use a new, private account-controlled Site/plugin with its own scope and secrets and a verified supported ingress. These are deployment design steps, **not a released turnkey native pairing wizard**.

1. Create a private owner-only Site and use reviewed source, database migration and MCP capabilities. No viewers, public endpoint or shared workspace. Verify the actual owner and access list first. Use a supported authenticated ingress which strips untrusted inbound headers; never assume a plain HTTP header proves identity.
2. Set origin/owner-gate and dedicated fresh scope/encryption secrets in managed service configuration, not source code/browser JavaScript/repo. Bind the scope to the verified actual owner according to code. Bootstrap must expire, be single-purpose and not expose account tokens. Verify a receipt before enabling owner-only status reads.
3. Start with explicitly fabricated nonpersonal data. Verify wrong-owner denial, wrong-origin denial, expiry, deletion/readback, no status in generic voice scopes, no cached results when hidden, and no owner content in logs. Do not expose the authenticated ingress directly outside its platform guard.
4. Only after a supported connection is established, let the owner deliberately publish the categories they want displayed. Use curated descriptions; no raw notes, sensitive financial/medical information, customer-level records, emails or secrets. Show named allowance and age, never equate a Codex allowance with a Dot quota.
5. Use semantic content digest plus item revisions to publish only if meaningful data changes. Periodic network reads must not invoke a model. A stale-data indicator (or unavailable screen) is not a reason to wake the model indefinitely. If event-capable supported infrastructure isn't available, explicitly describe a bounded temporary refresh arrangement rather than pretending it is push.
6. Physical pairing (not shipped): enter a short-lived pairing mode through a physical device action, scan a QR challenge in the owner's authenticated environment, approve a device identity, and issue a revocable purpose-specific credential. Store only that device credential in verified secure device storage; do not give the ESP32 a ChatGPT session, Site admin or long-lived account token. Use TLS validation, request bounds, nonce/expiry and replay resistance. Revoke and erase on owner command, lost device or transfer. Test both reboot persistence and revocation before allowing real content.
7. The device voice path needs actual microphone capture, transport, approved speech-to-text and response strategy, cancellation, TTS playback and a visible listening state. No open-mic or wake-word mode until explicit opt-in and profiling. No independent polling of the model for idle device data.
8. Verify no data shows from the previous owner after unpair, revocation, reboot, expiration or migration. Do not ship while any owner authorization boundary remains simulated.

## Model and provider choices

A ChatGPT subscription cannot be assumed to provide API credentials, a callable Dot endpoint or third-party bridge entitlement. Plain Wisp uses its own configured compatible endpoints. The goal for DotDock is a supported, explicit integration to the current owner's own Dot; it must not make an unrelated provider call and label that answer a Dot reply. If a supported event or secure tunnel feature is unavailable to the owner, keep live integration disabled. Never scrape the user's chat, reuse browser cookies, intercept internal APIs, embed private account secrets or weaken owner-only authentication to make this work.

## Production gate checklist

- [ ] Authenticated endpoint, independent owner isolation, device-scoped credential.
- [ ] Exact request-generation binding, response ID, expiry, validated schema, deduplicated ack and replay tests.
- [ ] No implicit model calls for status; no fake/live data interchange.
- [ ] Voice scope revocation, timeouts, cancellation, no capture while idle.
- [ ] On-device encrypted/validated credential lifecycle; end-to-end revocation.
- [ ] Real-device memory, CPU, microphone, speaker and recovery acceptance.
- [ ] Setup reproducible with a second authorized test owner; no source or secret changes.

### Physical pairing time window (synthetic commissioning)

A new device offer is valid for at most five minutes, and a relay session must outlive the offer. A late or cancelled offer cannot be confirmed or reused: restart pairing to generate a fresh P-256 key and ID and compare the new code on both sides. Only one pending offer per owner is permitted; an incorrect owner code revokes that exact offer. The longer human enrollment window does not alter the two-minute dashboard request TTL or 30-second authenticated request clock skew. The headless USB test permits a bounded 512-byte pairing receipt to accommodate the public key offer; ordinary dashboard receipts remain capped at 256 bytes. Actual account data is still disabled in this synthetic commissioning path.
