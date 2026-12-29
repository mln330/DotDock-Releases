# DotDock

A small, portrait touchscreen for your personal AI assistant: glance at active work, upcoming reminders and daily briefs, then ask for a new data-driven view. The ESP32 runs the interface; the assistant and any conversational models run elsewhere. Based on [Wisp](https://github.com/ethansunqing/Wisp) (upstream pin `7eb1b1da56f2c68d94d4e1afbd21a8171576ef63`).

> **Experimental, not an official OpenAI product.** The native touchscreen, protected owner-device link, dashboard sync, and real microphone/speaker voice have been exercised on a commissioned LCDWiki ESP32-S3 panel. Setup for a different owner and the first signed Wi-Fi OTA on physical hardware are not yet independently verified. The browser lab is a separate developer preview, not proof of actual device operation. Never type a ChatGPT session token or account credentials into the device.

## Public source snapshot

This is an owner-neutral source release based on the credited upstream Wisp
commit above. No private deployment history is included. Each owner provisions
their own authenticated gateway, protected hardware and data scopes. Native
signed Wi-Fi OTA supports explicit checking, optional idle background
manifest checks, a notification banner and owner-confirmed installation.
This portable source snapshot is not itself signed firmware; only independently
verified release images should be installed.

The legacy demonstration WASM assets retain their executable code and section
layout but were redacted in their data segments to remove old absolute build
paths and a private demo name. Embedded copies and asset receipts were
regenerated; all standalone modules were WebAssembly-validated and the v8
native rehearsal tested. Firmware releases are built afresh from source.
See [OTA](dotdock/ota/README.md) and the [owner gateway](dotdock/protected-device-gateway/README.md).

## Set up with your own Dot

Start with the [Dot agent setup guide](docs/DOT-AGENT-SETUP.md). Scan the setup-guide QR or give your own Dot that guide URL; the actual pairing QR is separate. Read release notes for any Dot-side changes before installing an update.

## Choose a setup path

| Path | Use it for | Status |
| --- | --- | --- |
| Browser display lab | Preview the 320 × 480 interface; exercise native touch, status and generated dashboards | Compiled v23 renderer preserved; hosted owner status tested |
| Experimental DotDock firmware | Bench-testing the actual ESP32; intended eventual personal Dot integration | Exact v23 overlay cross-linked into a pinned ESP32-S3 build; offline full bench image assembled and checked; hardware acceptance pending |
| Plain Wisp | Working fallback with model-provider profiles, voice and its own on-device applications | Separate board-specific firmware candidate; still requires device acceptance and an explicitly configured provider |

See the [live Dot-to-native-renderer QA receipt](docs/DOTDOCK-E2E-COMMISSIONING-RECEIPT.md) for the verified one-shot event integration and remaining microphone, hardware, and persistent-pairing gates.

See the [two-board commissioning and demo guide](docs/COMMISSIONING.md) for the exact offline-verified DotDock and Wisp packages, their distinct limitations, and a practical test sequence.

**If the priority is an immediately usable physical assistant, prepare the fallback first.** Keep its complete board-matching firmware and assets; do not destroy it when testing DotDock. The fallback is a separate Wisp assistant, not a shortcut to your personal ChatGPT Dot.

## 1. Hardware checklist

- **LCDWiki ES3C35P / ESP32-S3 N16R8:** 3.5-inch, native portrait 320 × 480 IPS ST77922 display, touch, 16 MB flash, 8 MB octal PSRAM, ES8311 audio codec and onboard MEMS mic. A visually similar CYD/Hosyond screen is not sufficient: compare the model label, board revision, pinout and physical dimensions first. [Board notes and instructions](boards/lcdwiki_es3c35p/README.md) · [LCDWiki specifications](https://www.lcdwiki.com/zh/3.5inch_ESP32-S3_Display).
- **5 V USB-C supply and data-capable USB-C cable:** connect to a computer for the initial setup. A charge-only cable will not expose the serial interface. A suitable supply can be used for desk operation after commissioning.
- **Matching kit speaker:** verify that your exact board kit includes a compatible speaker and that its connector matches. If absent, obtain the board-vendor recommended impedance/wattage and matching plug before buying/connecting a speaker. Do not short the amplifier outputs. No extra ESP32, battery, microphone module, wiring harness or soldering is intended for the matching kit.
- **Four mounting screws** (the case design derives from M3 × 12 mm hardware). Dry-fit and verify actual screw depth against the PCB/glass before using that length. Do not tighten against the display.
- Optional microSD card for Wisp scenes/storage, as required by your configuration; use a known-good supported FAT card. Not needed just to power on the display.

## 2. Print the portrait enclosure

Use only the current paired files, in their supplied print orientations:

1. [Bronze front bezel — NO SUPPORTS](hardware/print/01-Brassworks-Instrument-Bezel-NO-SUPPORTS.stl)
2. [Graphite rear stand — CONTINUOUS POSTS](hardware/print/02-Graphite-Portrait-Stand-CONTINUOUS-POSTS.stl)

Suggested two-tone finish: satin/matte antique brass or bronze front, charcoal/graphite rear. The decorative lines and markings are built into the model, so paint or multiple filaments are optional.

Suggested **Centauri Carbon, PLA, 0.4 mm nozzle** starting settings (not a printer-specific validated profile):

| Setting | Front | Rear |
| --- | --- | --- |
| Layer height | 0.20 mm | 0.20 mm |
| Walls | 3 | 4 |
| Top / bottom layers | 5 / 4 | 5 / 4 |
| Infill | 15% gyroid | 15% gyroid |
| Outer wall speed | 70–90 mm/s | 70–90 mm/s |
| Brim | 3–5 mm if adhesion requires | 3–5 mm if adhesion requires |
| Supports | Off; inspect slicer first | Off; inspect slicer first |

Use your filament manufacturer's temperature profile; do not scale the STLs. PLA is fine for indoor desktop use; keep it away from high heat or sun. The continuous-post rear replaces earlier rear revisions with collar/ledge overhang problems. Four post channels, front mating clearance, nominal USB-C/speaker clearance and detached islands were digitally checked. **No actual physical fit or final slicer toolpath has been verified.** Inspect *every* layer in your slicer, especially the lower two mounting posts and each side rail. Tiny decorative/vent bridges may remain. If a screw boss starts in air, stop and report the layer screenshot; do not compensate by scaling or forcing the print.

The case was adapted from a different display enclosure. Nominal reference board envelope is approximately 54.5 × 101.5 × 10.5 mm; the rear recess was checked against an assumed 43 × 30 × 11 mm speaker envelope and USB plug clearance, not a measured delivered board. Measure the display, connectors and speaker before closing the case. [CAD attribution and geometry details](hardware/README.md).

## 3. Assemble

1. With USB disconnected, remove the parts from the build plate and check vent holes, four mating features, and cable cutouts. Remove loose filament; do not drill into or trim an installed PCB.
2. Identify the physical USB-C, onboard microphone opening, speaker receptacle, BOOT and RESET controls. Verify that the front bezel does not press on the display glass or obstruct access needed for flashing.
3. Dry-fit the touchscreen into the bezel from behind, with the native 320 × 480 portrait orientation. Keep screws and edges away from the glass and exposed electronics.
4. If the kit contains a matching speaker, connect it **while unpowered**, seat it in the rear speaker recess, and route its wires clear of the posts and any hot or sharp surfaces. Keep the sound opening and microphone exposed. Do not use loose conductive fasteners or tape over the mic.
5. First bench-test with the enclosure open: power, flash (below), audio, touch, wireless setup. A board-only test is easier to troubleshoot than sealed hardware.
6. Disconnect USB, mate the rear without squeezing the speaker/wiring, align all four screw holes, and thread the screws by hand. If they bottom out, catch the board or require force, stop and select the correct screw length. Check cable clearance with the actual plug before tightening. Close the case only after full hardware acceptance.
7. Reconnect USB-C power and verify that the stand is stable, no components are pinched, and audio and touch still work.

## 4. Try the browser lab first

The stored **v23** `.mjs` and `.wasm` pair in [browser/dist](browser/dist/) comes from actual native renderer code. Run local fixtures (see [testing guide](docs/DOTDOCK-TESTING.md)) before owner pairing. A simple static localhost server can show static previews but **cannot emulate the private authenticated status or live voice endpoints**:

```sh
python -m http.server 8080 --bind 127.0.0.1 --directory browser/dist
```

Open <http://127.0.0.1:8080/>. Test local examples, native touch and themes. Where supported, permission-controlled browser voice rehearsal does not contact your Dot; if you choose a browser speech provider when on-device recognition is unavailable, that provider may process audio. Never mistake a local sample, screenshot or synthetic relay response for real account data.

## 5. Build, back up and flash

Use ESP-IDF **v6.0.3**, CMake/Ninja, Python tooling and the `lcdwiki_es3c35p` board package. Windows developers can use the official ESP-IDF PowerShell environment for native builds or the POSIX shell recipe under WSL/Linux; ensure the actual COM port is accessible to whichever environment runs esptool. [ESP-IDF documentation](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) · [board instructions](boards/lcdwiki_es3c35p/README.md).

From the repository root in an activated IDF shell:

```sh
idf.py --version                    # confirm v6.0.3
bash dotdock/build_firmware.sh
```

The script builds the **historical base** for the board, then creates a full merged image and SHA-256 receipt in `firmware/build-dotdock/`. It does not integrate the v23 renderer overlay. The exact v23 overlay has been cross-linked using the pinned base build and verified as a 4,133,104-byte ESP32-S3 app (12.4% OTA slot free), and an exact matching 16 MiB offline bench image has subsequently been assembled and checked. It is **not a connected-Dot release**; no physical board has booted it. See [the bench image evidence and instructions](docs/DOTDOCK-BENCH-IMAGE.md) and [v23 validation](docs/validation-v23/). Do not flash until board identity, backup, matched recovery and bench-test readiness have been verified. Plain Wisp is the separate fallback. See [the exact build and acceptance evidence](docs/DOTDOCK-TESTING.md).

Before first flash:

- Identify the exact port (Windows e.g. COM4, Linux e.g. /dev/ttyACM0). Close other serial monitors. If absent try a known-good data cable; for the matching board, hold BOOT, tap RESET, release BOOT to enter download mode.
- Record the detected chip, flash ID/size and board revision. Back up the stock image read-only. Avoid reading or publishing that backup's contents; it can contain Wi-Fi or account settings. Keep it private, encrypted and local. If eFuse/security settings prohibit backup or flashing, **stop**, do not bypass protections.
- Check that plain-Wisp fallback (or the stock vendor image) is available, board matching, and checksummed.

Example read-only identification/backup commands, substituting the actual port:

```sh
python -m esptool --chip esp32s3 --port COM4 flash-id
python -m esptool --chip esp32s3 --port COM4 read-flash 0x0 0x1000000 stock-backup.bin
```

Only for confirmed N16R8 16 MB flash. After full linked firmware, checksums and board identity are verified, explicitly choose the intended image. First-flash example from an activated IDF environment:

```sh
cd firmware
idf.py -B build-dotdock -p COM4 flash monitor
```

This writes the matched bootloader, partition table, app and required assets generated by that build. Alternatively use the verified merged image at address zero per the board's flash instructions. Never mix assets or partition layouts from different builds; font updates may require separate font partitions. Flashing a complete new layout can replace factory firmware and settings. For fallback restoration use the matching full fallback image and assets, not just the older application binary.

## 6. Set up software on the device

**Plain Wisp fallback**: boot its board-matching image, select Set up Wi-Fi on the display, and follow the shown QR/console flow. On the same trusted LAN, find the admin console (Wisp defaults to `http://wisp.local:8900`) and authenticate using the device-shown code. In Models select separate chat, speech recognition and speech synthesis profiles your owner controls; use an independently authorized compatible service, not another person's account or server. Test each profile and select it active. Profile credentials are secrets; avoid exposing the admin console to the internet. A ChatGPT subscription alone is not an API key or evidence that a model endpoint is included. [Original Wisp instructions](README.wisp.md).

**DotDock**: boot unpaired and verify its no-link state and offline samples. No approved reusable physical pairing flow is shipped in this baseline. Leave network actions disabled until the hardware device credential, revocation, TLS, pairing and independent authorization have all passed review and acceptance. A supported owner-private Site/plugin may be configured by its own owner for read-only browser testing, not by copying someone else's link, keys or identifiers. [Owner connection architecture and limits](docs/DOTDOCK-CONNECTION.md).

## 7. Acceptance and demos

Before giving the device to its owner:

- Boot and serial log: 16 MB flash / 8 MB octal PSRAM on expected board, no panic/reboot.
- Correct orientation, colors, all four touch corners, dark/light theme where supported, standby/wake and visible navigation.
- Audio: record then play back; verify microphone, speaker, volume, no severe distortion, and no speaker cutout when capture ends. This is a physical-device test, not browser-microphone evidence.
- Wi-Fi connect/reconnect, time, TLS, correct unpaired/paired owner identity; revoke/unpair/reboot and verify privacy.
- Open/reopen local timer, material/cost examples, scroll long reports and generate fresh bounded dashboard examples. Use the actual renderer, no screenshot overlays.
- Stress-test the display and audio together and measure internal RAM, PSRAM, largest contiguous free block, stack high-water marks, UI redraws, latency and reconnect behavior. [Hardware gate checklist](docs/DOTDOCK-TESTING.md).

Demonstrate safe, data-only views: the weather with source/as-of time; a sports result comparison; a workshop print-material estimator with an interactive bounded input; a utility-usage chart from synthetic numbers. Home should remain uncluttered, with the option to open an item or report for detail. Real owner status must never silently show synthetic examples when unavailable.

## Repository map

- `components/`, `firmware/`, `boards/`, `simulator/` — Wisp base and experimental DotDock core.
- `dotdock/current-renderer/` — current v23 native renderer source and fixtures; historical incremental build harness.
- `browser/` — private lab renderer, lab/relay source, migrations and matching compiled artifacts.
- `hardware/` — exact current printable files, CAD sources and separate enclosure attribution.
- `dotdock/VIEW-CONTRACT*.md` and [v3 contract](browser/renderer-src/interactive-preview/VIEW-CONTRACT-V3.md) — bounded view schema.
- [Testing and evidence levels](docs/DOTDOCK-TESTING.md) · [Connection/security design](docs/DOTDOCK-CONNECTION.md) · [Prior art and next steps](docs/DOTDOCK-RESEARCH.md).

The software retains the original Wisp [Apache-2.0 license](LICENSE) and [third-party notices](THIRD_PARTY_NOTICES.md); the case is separately licensed as a noncommercial share-alike remix (see [hardware notice](hardware/README.md)). This repository contains no live credentials, owner-specific provisioning or account session. Keep development private until licensing, privacy and the production release gates have been reviewed.

## Current overnight work

See [Activity navigation](docs/ACTIVITY.md), [overnight v21 validation](docs/OVERNIGHT-VALIDATION-V21.md) [v22 validation](docs/OVERNIGHT-VALIDATION-V22.md), and [line-chart schema](docs/VIEW-LINE-CHART.md), and [v23 integrity and soak evidence](docs/OVERNIGHT-VALIDATION-V23.md).
