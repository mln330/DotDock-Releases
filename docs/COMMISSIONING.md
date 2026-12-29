# Two-board commissioning and demo guide

A practical decision path for the 3.5-inch LCDWiki/Hosyond ES3C35P. All three images described here are **offline verified candidates**, not hardware-tested or connected-Dot releases. First identify what actually arrived; never flash based only on a listing or an identical-looking case.

## Choose the first test

| Image | Exact source | Use | What's still missing |
|---|---|---|---|
| DotDock v23 | v23 renderer and pinned ESP32-S3 base | Native Activity, chart and UI bench acceptance; keeps the eventual Dot integration design | Physical boot/audio, secure device pairing, live native transport |
| Plain Wisp | Wisp `7eb1b1d` | Known board-specific compiled baseline; locally installable maker demos and fault isolation | Physical boot/audio, provider enrollment and current model compatibility; do not enter real credentials into baseline during bring-up |
| Wisp combined voice/admin | Wisp `2614446` | Optional owner-controlled provider and five-minute locally gated setup; no dependency on another person's computer for daily use | Physical gate/audio/voice and provider acceptance; persistent keys are plaintext and enrollment HTTP is unencrypted |

For an immediately useful gift, prioritize the Wisp baseline physical checks if voice with the recipient's own compatible provider is the goal; choose DotDock v23 if evaluating the custom display experience first. Do not assume a ChatGPT Pro subscription grants a usable API key. The fallback packages document their available routes; verify the recipient's actual permitted service, current model availability and any costs before enabling live requests. Never use another owner's tokens or compute service.

## A/B hardware routine

1. **Board B: keep factory stock.** Label both boards. Confirm the actual board revision, screen/flash/PSRAM, speaker inclusion and connector. No second flash is needed to diagnose a blank or unresponsive board A.
2. **Board A: test only after the exact identity and recovery path are established.** Confirm correct USB data port/flash identification read-only. Make two private 16 MiB stock backups and compare SHA-256 and size. Keep a known good recovery copy locally; do not commit factory dumps or upload them. If backup/security state blocks the procedure, stop. A full merged image overwrites the ranges it spans, including saved settings.
3. Cold-boot each stock unit from the same known USB cable and supply, check display/touch/audio if stock software allows. For chosen offline firmware on A, verify both downloaded ZIP and image SHA-256, then use the matching instructions for that image. Do not write B. If a display is blank after a soft reset, try one true USB power cycle and compare with the untouched board before another write.
4. Check panel orientation, red/green/blue, all four touch corners, taps/swipe, brightness, standby/wake, and reconnect. Capture serial diagnostics: WISP_BOOT_REPORT, WISP_PERF `mem`, `diag`, `bench scroll 10`, and the actual device screenshot/video. Compare tap-to-visible LCD updates, not just host timings.
5. Connect the matching speaker while unpowered. Test recording and replay at low volume before and after a recording; inspect mic and speaker path with the case loose. Check swipes and Ask/Stop or equivalent device controls while capture/playback is active once implemented. Shared I²C control means separate tests alone are not enough. Keep the downward-facing mic and vents clear. Do not tighten the enclosure until physical checks pass.
6. Run the offline demos, then evaluate actual Wi-Fi/voice/owner-provider on the intended owner-controlled service with explicit provisioning. Do not use the combined candidate on an untrusted LAN. Its local enrollment gate limits exposure but HTTP enrollment and plaintext key storage remain important constraints, so leave it unprovisioned unless the owner accepts those conditions and can use a restricted, revocable key. No live credentials or charges are needed for offline physical tests.
7. End with the recipient's computer and account independence, working speaker, normal wake, clean power cycle, a recovery plan, and sealed administration. If the custom Dot's supported pairing isn't usable, do not promise a working live Dot; provide the Wisp path only if actual physical and provider acceptance succeeds.

Physical acceptance checklist: [testing](DOTDOCK-TESTING.md), [v23 bench image](DOTDOCK-BENCH-IMAGE.md), and [hardware/print](../hardware/README.md).

## Three useful demonstrations (not a hardware claim)

- Wisp local print dashboard: synthetic printer progress with a touch-controlled Advance button; does not touch a real printer. Material calculator: 235 g at 24 currency units/kg gives 5.64, unit conversion and touch controls. Maker timer: 30-second local reminder. All three scene packages are in the exact Wisp fallback archive and were installed/opened with the official CLI in prior simulator tests. Use the archive's actual CLI/setup instructions; the combined gate disables scene uploads, so only stage them on the trusted credential-free baseline before the documented same-layout app-only upgrade, if choosing that route.
- DotDock owner-lab: tap Active Work to open In progress and Completed; tap a row for full detail, change dark/light mode, and scroll a daily brief. Verify the displayed statuses are genuinely current or explicitly unavailable.
- Generic future requests after supported owner voice pairing: ask for an inventory of workshop spools and quantities, a line chart of print times for a week, or a two-column comparison of materials with cost and units. These are examples of the compositional view schema, not built-in topic-specific apps. Ask for a sports bracket or other unrelated view to test generalization. Use actual sourced data if available, otherwise explicit samples; never pretend offline fixture data came from live systems.

## Verified fallback archives

Use the already saved exact original packages, never a similarly named older image. The original plain Wisp and combined candidate ZIPs both passed whole-archive SHA-256, embedded manifests, six flash-region byte comparisons and erased-gap checks. The combined app-only copy matched its app byte-for-byte. All three (including v23) have the same partition-table hash; that does **not** establish the active slot or authorize switching images. The two Wisp full images are 16,259,560 bytes; DotDock v23 is padded to a full 16,777,216 bytes. Use their instructions; do not mix bootloaders or write a raw merged image just to update an app.

From the project checkout, verify the exact saved archives without unpacking:

```sh
python dotdock/hardware-qa/verify_wisp_fallback.py /path/to/Wisp-Standalone-ES3C35P-7eb1b1d.zip /path/to/Wisp-Combined-Voice-Admin-2614446.zip
```

The [read-only audit receipt](validation-v23/wisp-fallback-archive-audit.json) records exact sizes, hashes, each partition, and the still-unverified physical boot state. The guard verifies only these pinned artifacts, not physical safety, secret-vault behavior or live service compatibility.
