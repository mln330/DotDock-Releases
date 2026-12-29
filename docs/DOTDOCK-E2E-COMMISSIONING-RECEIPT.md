# Live Dot event commissioning receipt

Date: December 23, 2026 (Pacific time).

This is a controlled, owner-private, **synthetic QA** run. It did not represent
a user's spoken request and did not capture audio, change an account, access
personal connected apps, or trigger an external action. The one-shot task was
explicitly armed for at most 118 seconds, not a persistent live service.

## Actual provider and renderer path

| Check | Result |
| --- | --- |
| Owner-private Site and scoped commissioning HMAC | Passed |
| OpenAI signed subscription verification | Passed |
| Genuine provider webhook acceptance | HTTP 200 |
| Actual event-triggered Dot task | Received and executed; no manual wake |
| Exact opaque request claim | Once, labeled QA synthetic; not user speech |
| Dot-created generic declarative ViewSpec | Planet-size comparison, relative bar chart and actual diameters |
| Publish response | Ready, non-idempotent first publish |
| Pinned compiled native LVGL WebAssembly | 320 × 480 framebuffer, 153,600 pixels |
| Render acknowledgment | Passed, exact view digest checked |
| Payload retention | Transcript and rendered view removed after acknowledgment |
| Task | Completed, disabled; actual unsubscribe revoked the subscription |
| Callback credentials | Encrypted callback payload erased; no queued callback jobs |

The helper logged 41.435 seconds from startup to final native render ACK
(includes waiting for subscription, verification, event transport, Dot wake,
claim, model response and rendering). The event callback request completed
approximately 0.6 seconds after its pinned TLS connection. These are
commissioning measurements, not actual voice-response or ESP32 timings.

The native rendered framebuffer SHA-256 was:
`7aca39572b61dbb248d5e0d6fccc2064a4413e41ef1ae210ee9d675c02105b90`.

Native QA renderer source module SHA-256:
`875bb654309bbc918c96ed207d77ed048970db1ab949d8beee7b85a5b24fb516`.
WebAssembly SHA-256:
`74dcd6fa16c76ade79f00c426e23dfc39728e0c9e05a6255f796837357ade49c`.
On Windows, extract those exact files from Git objects when line-ending
conversion changes the source-module hash. Never bypass the pinned hash.

## Headless hardware screen

`node firmware/headless/screen-script-fixture.mjs` passed on Linux and Windows:
32 frame requests, 14 pointer taps, two viewport sizes, four accepted and two
rejected generic views, transport failure/recovery, cancellation and hidden-page
polling, with no external network calls. The fixture executes the exact shipped
HTML script in a deterministic browser adapter and uses the actual compiled
LVGL renderer. It is not a real browser or physical ESP32 measurement.
The separate tile fixture validates the 40-tile RGB565 frame format and
rejects duplicate, incomplete, and malformed data.

## Remaining acceptance gates

- Authenticate the regular private emulator in the owner's browser and use its
  native Ask / Stop interaction with the actual phone microphone. Actual browser
  microphone permissions and speech recognition were not exercised by this test.
- Connect, identify, back up and validate the spare ESP32 board; run actual
  Wi-Fi, native framebuffer, touch, heap, CPU and reconnect measurements.
- Validate the shipped 3.5-inch screen, speaker and microphone with the real
  device and the printed enclosure; retain the Wisp fallback.
- Implement and review repeatable narrow device pairing and long-lived
  event delivery. This QA used a trusted computer helper with a short-lived
  RAM-only credential and is **not** approval for a persistent service,
  a general-purpose device credential, exposing the home network, or shipping
  account/session tokens on the ESP32.

The deployed site returns to voice offline outside a private supervised test.
