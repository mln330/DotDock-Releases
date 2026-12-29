# Actual Heltec ESP32-S3 headless bench — December 23, 2026

The exact S3 8 MB image in [build-receipt.json](build-receipt.json), source
`e24b88f1651203f343d4aa2e1bb68e8504a30d98`, was flashed to an owner-authorized
Heltec LoRa 32 ESP32-S3 spare after preserving and verifying its entire original
8 MB flash. Image writes and independent flash verification both passed.
The original backup stays local. No identifiers, Wi-Fi credentials, or account
data are included here. Radio operation was not tested.

| Public synthetic dashboard | Render wall time | Free internal heap after |
|---|---:|---:|
| Workshop sample | 446,913 µs | 230,560 B |
| Weather | 552,643 µs | 219,208 B |
| Sports | 577,004 µs | 221,640 B |
| Signed line | 394,489 µs | 229,900 B |
| Eight line charts × eight points | 642,125 µs | 196,628 B |
| Nested dashboard (fresh boot, recovery run) | 523,167 µs | 226,172 B |

All six successful requests matched their request ID and SHA-256, rendered
153,600 virtual pixels, and returned matching runtime metrics. Worst observed
boot-minimum free internal heap was 161,608 B (~158 KiB); largest available
internal block after the eight-chart request was 120,832 B. A malformed chart
range was rejected. A separate first nested attempt produced exact coverage
but the host missed its metrics line: **not counted as a passing metrics run**.
A fresh boot and raw buffered serial capture recovered, matching both lines.

The host USB CLI now assembles LF-terminated protocol lines across partial
reads and timeouts instead of parsing individual read results as whole lines.
Bounded host fixtures cover partial/empty reads, coalesced metrics and ACKs,
overlong log discard, duplicate/malformed receipts, wrong receipt types and
clear operation. This change is host-only; it does not require reflashing the
board. Physical re-verification of the revised host CLI remains outstanding.

Not established by these tests: actual LCD pixel output (this is virtual
coverage), touch/browser UI on the owner's phone, speaker, microphone, CPU
utilization, real Dot-to-device request, or long-lived standalone pairing.
Measured render time is wall time, not CPU time; boot-minimum heap is not a
per-request peak. The original ESP32 target has only been cross-linked.

## Corrected host adapter follow-up (December 24)

The corrected host USB CLI was run again on the same real spare, with no
reflash or reset: exact 153,600-pixel virtual coverage and matching metrics
passed (374,004 µs wall time, free internal heap 229,728 B after render).
The existing trusted JS QA adapter also sent canonical public sample bytes
through its actual Python serial child to the chip and accepted the exact
render receipt in 1,283 ms, refusing a second attempt. One preceding custom
chart attempt did not produce an accepted receipt and is not counted as a
pass. This proves the trusted host-to-device path, not a new genuine Dot
event or microphone request. No account or Site credentials reached the board.
