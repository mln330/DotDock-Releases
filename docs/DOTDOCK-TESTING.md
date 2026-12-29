# Testing and reproducibility

Keep the experimental firmware, browser demo and real-device release distinct. A compiled portable UI can be pixel-accurate for its 320 × 480 buffers without emulating real audio, RF, DMA, LCD timing, internal SRAM fragmentation or CPU behavior.

## Evidence ladder

| Evidence | What it establishes | What it does not establish |
|---|---|---|
| Unit / schema tests | Pure behavior and malformed-input rejection | UI, real transport or hardware |
| Actual compiled C++ / LVGL WASM | Layout pixels, touch controls, scroll, theme, portable state and rendering | Real ESP32 memory/CPU, display flush, audio, wireless or account access |
| Browser + local fixture relay | Native screen event path and synthetic HTTP/request/ack behavior | Real Dot/model access, authorization platform, hardware audio |
| Private hosted owner test | Certain real owner/status data delivery or supervised voice event at that time | Reproducible pairing for another owner, always-on voice or physical device |
| ESP32-S3 source/object compilation | Target compiler and headers accept the code | Complete binary link or partition fit |
| Full target link/size report | Full artifact and static RAM/flash estimates | Physical boot, runtime fragmentation, audio, TLS, power or touch |
| On-board benchmark with matching binary hash | Actual board, physical display/audio, resource and latency under observed loads | Other board revisions or future loads |

Baseline v21 development evidence: read-only owner status and mobile detail interaction worked in a private browser; full compiled native renderer report reader and theme fixtures passed. Latest ESP32-S3 home/scene objects compiled. The underlying Day 1 target firmware linked earlier (historic app size 0x3a4d00 / 0x480000; **not** a v21 size measurement); the latest board link was later verified separately for v23 (see below). Actual physical audio and ongoing live Dot voice are not verified by that history. QEMU previously crashed before boot output, so no valid ESP32 emulator boot result is recorded. A physical-device test remains necessary.

## Fresh checkout: native base simulator

Requires CMake >=3.24, Ninja, SDL2 headers, libcurl/zlib, Python and a C++20 compiler. Use a low parallelism to prevent host memory exhaustion.

```sh
cmake -S simulator -B build/sim -G Ninja -DDOTDOCK_SYNTHETIC_DEMO=ON
cmake --build build/sim --target wisp_sim dotdock_test dotdock_voice_test dotdock_scene_test -j2
ctest --test-dir build/sim -R '^(DotDock|Vm\.|RunLua\.|PatchBatch|Reactive|Schema)' --output-on-failure
build/sim/wisp_sim --shape rect --panel lcd --http-port 0
```

This exercises the base native shell, **not the separately preserved v23 source overlay**. Existing controls, build scripts and old tests may differ from the latest lab; record the source and asset hash you actually use. An unpaired build uses `-DDOTDOCK_SYNTHETIC_DEMO=OFF`. Synthetic mode is for host-only testing, not release.

## Fresh checkout: current native LVGL renderer

Install/activate the pinned Emscripten environment (development used 7.0.5) and populate the pinned ESP-IDF managed dependencies (LVGL and ArduinoJson) from the firmware lock via the IDF board setup/build. In an activated shell:

```sh
emcmake cmake -S dotdock/current-renderer -B build/dotdock-wasm -G Ninja -DDOTDOCK_SYNTHETIC_DEMO=ON
cmake --build build/dotdock-wasm -j2
```

Current portable CMake uses the repository's component source with latest overlay headers and sources. For independently populated matching dependencies use `-DLVGL=/path/to/lvgl` and `-DARDUINOJSON=/path/to/ArduinoJson/src`. `-DDOTDOCK_SOURCE=/path/to/matching/repo` can select matching base source if deliberately building a detached overlay. A separate clean v21 CMake build (543 steps, with matching cached base dependency roots) and actual theme/report-reader fixtures passed. That does not establish clean build on arbitrary toolchain versions or complete ESP32 firmware. The older `dotdock/current-renderer/build.sh` retains the historical incremental method and cache locations; use CMake for portability.

Run fixture modules against the **same matched artifact pair**, not any earlier version. The following isolated recipe avoids changing the committed files, and lets fixture outputs remain disposable:

```sh
root="$PWD"
qa="$(mktemp -d)"
mkdir -p "$qa/dist"
cp "$root"/dotdock/current-renderer/*fixture.mjs "$qa/"
cp "$root"/build/dotdock-wasm/dotdock-renderer.{mjs,wasm} "$qa/dist/"
(cd "$qa" && node theme-fixture.mjs && node report-reader-fixture.mjs)
```

Repeat against the exact stored v23 artifact pair for distribution checks (copy the two files from `browser/dist` into the temporary `dist` as `dotdock-renderer.mjs` and `.wasm`). Fixtures may write RGBA frames. Inspect at native size as well as a scaled phone size; compare light and dark. Do not equate an old static mockup with the new running renderer.

## Offline browser and relay integration

Recent Node (24 tested; required support for WebAssembly, WebCrypto, fetch and node:sqlite) and Python. From the repository root:

```sh
# Native status flow + screen events + report swipe using committed browser assets:
(cd browser && node unified-lab/status-ui-fixture.mjs)

# Normal emulator voice flow with synthetic recognition and endpoint responses:
(cd browser && node unified-lab/ui-fixture.mjs)

# Independently exercise bounded decision semantics:
node --test dotdock/decision-contract/decisions.test.mjs

# Actual status Worker validator and encrypted SQLite schema, no network:
root="$PWD"
qa="$(mktemp -d)"
cat "$root/browser/unified-lab/generic-worker.mjs" \
    "$root/browser/unified-lab/status-worker.mjs" > "$qa/combined.mjs"
cp "$root/browser/unified-lab/status-worker-fixture.mjs" \
   "$root/browser/drizzle/0004_status_snapshots.sql" "$qa/"
(cd "$qa" && node status-worker-fixture.mjs)
```

Verified on the committed v21 artifact: status UI (including dark/light, report navigation and scaled phone swipe) passed; decisions 12/12 passed; status SQLite owner binding, encryption, expiry/erase, invalid input and wrong owner/key/origin passed. The old voice fixture used a v14 import and outdated Ask y-coordinate; updating it to v21 and the current Ask/Stop hitbox verified arbitrary recognition, synthetic same-origin request, validated view and matching ACK. Re-run after any touch-layout or asset filename change. The test uses a fictional moon question, no personal information and no actual microphone or remote model.

Do not run the network-facing historical `browser/unified-lab/fixture.mjs` against a deployed private or public domain unless a separate authorized fixture-only endpoint has been set up. Never manufacture owner authentication headers in a real deployment.

## Generative view coverage

Independent requests should produce composition, not weather or sports-specific code. Generate **synthetic or public** fixtures for categories such as:

- Sports tournament: two-team result rows, dates, venue/round, status and missing scores.
- Workshop: remaining spool material, print queue, cost calculation, failure detail.
- Energy use: neutral line/bar comparisons, positive/negative/change values, units and as-of date.
- Travel or timer: metrics, multi-day equal-width rows, time, progress and offline state.
- Novel request outside prior samples: picture-free astronomy comparison, garden watering schedule, pantry quantities, calendar overlaps or tool inventory. Include text with long labels/values and absent data.
- v3 bounded local calculator: min/max, precise steps, exactly supported unit labels, repeat reload preservation, changed definition reset, invalid division/range rejection.

Apply a repeatable seeded corpus. Verify exact raw serialization and schema admission, renderer acceptance, viewport, taps and scroll, meaningful labels, no off-screen controls, no hidden old account data and usable contrast in both themes. Include invalid cases (unknown type or fields, duplicate/escaped duplicate keys, malformed UTF-8, dangerous string patterns, oversize payload/depth/list, non-finite numbers, old request/revision and expired view). Reject safely, never execute or silently substitute unrelated data. Source-as-of and units matter more than decorative flourishes. A fixture chart is not evidence of real data ingestion.

## Physical ESP32-S3 acceptance and performance

Before changing firmware, record board revision, ESP-IDF version, git hash, binary SHA-256, partition file, board profile and detected flash/PSRAM. Follow [board acceptance](hardware/lcdwiki_es3c35p.md). Run full build/link, confirm footprint in partition and static DRAM/IRAM, and save build size output:

```sh
cd firmware
idf.py -B build-dotdock size
idf.py -B build-dotdock size-components
```

Ensure the exact current native source is integrated for the target and confirm no host-only synthetic definition. For a release, a matching hardware test is essential; do not call object-only compilation or WASM a full ESP32 benchmark.

**Suggested engineering targets** (not measured results or guaranteed board limits):

| Metric | Proposed release target |
|---|---|
| App partition | At least 10% free after full link; matched boot/font asset partitions |
| Internal SRAM + DMA | Log free, minimum free and largest contiguous blocks; largest usable block must exceed worst-case allocation with a measured margin; target ≥20 KiB margin beyond peak simultaneous demand, pending baseline |
| PSRAM | Observe high water and largest block; target ≥10% capacity uncommitted during peak, no steady leak |
| Task stacks | Per relevant task high-water reserve ≥1 KiB under workload or a measured justified margin; ESP-IDF values are bytes |
| UI response | P95 tap-to-first-feedback ≤150 ms, no blocked touch while network/voice pending |
| Display updates | Aim for ≥10 fps during scrolling, avoid tearing and unnecessary full redraws; actual panel QSPI speed sets ceiling |
| CPU | Measure per-core and scheduler idle under simultaneous rendering/network/audio; no watchdog, sustained saturation, audio underrun or starvation |
| Relay | Record queue acceptance, claim, response, first display and ACK separately; no model latency claim from local fixtures |
| Soak | 30 min rapid stress + overnight mixed idle/activity, reconnect and expiry; no unexpected reboot or increasing memory use |

Use ESP-IDF `heap_caps_get_free_size`, `heap_caps_get_minimum_free_size`, `heap_caps_get_largest_free_block` for internal, DMA-capable and external-capability classes; `uxTaskGetStackHighWaterMark` for stacks; `esp_timer_get_time` for local intervals and enabled FreeRTOS runtime stats for CPU. Use correct capability combinations (e.g. MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA) and measure after initialization and while capture/playback, TLS, scene generation and redraw overlap. Do not infer actual free memory from the static map. Reference [ESP-IDF heap API](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/mem_alloc.html), [RAM guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/performance/ram-usage.html).

A full 320 × 480 RGB565 framebuffer costs 307,200 bytes (300 KiB); double buffering costs 600 KiB. Partial render buffers and a bounded tree are attractive, but the target DMA constraints, dirty regions and codec buffer behavior must be measured rather than guessed. WASM linear memory and cloud CPU timing are not valid ESP32 measurements.

Capture actual board screenshots via a debug-only USB/serial diagnostics path or camera, then replay a common touch/scroll corpus. Keep hardware diagnostic endpoints local, disabled in normal operation, and never expose private screenshots. Verify the real display, brightness, wake, touch, microphone, speaker and Wi-Fi/microSD with the case open *and* closed. Specifically play audio after stopping capture: the codec uses shared control state and this transition is a known board-port risk. Test two separate owners only after a supported pairing mechanism is reviewed and available.

### Latency worksheet

Log timestamps and correlation ID, not spoken text or private content:

1. Tap → visible listening feedback.
2. Stop → transcript ready (physical board STT separate from browser recognition).
3. Transcript sent → accepted/queued.
4. Queue accepted → claimed/first response.
5. View received → validated → first physical LCD flush → readable display.
6. Response acknowledgment; cancellation/no-response timeout and reconnect.

Report count, median, P95, max per stage, failure rates and exact hardware/build. Separate local latency from model/cloud queue latency. Compare the same fixture sizes and workload on both paths. Never use fake response timing as real Dot performance.

## Release and rollback

Do not flash an unverified or mismatched binary. Confirm safe recovery with a full known board-matching image and assets, restore stock or the independently verified plain Wisp fallback as needed, and discard any test pairing credential. Keep the device unpaired if production pairing, live audio or real-owner authorization cannot be completed. Record which gates are pending and why.

For the v22 combined result, see [v22 validation](OVERNIGHT-VALIDATION-V22.md). For the exact v23 target-link integrity, current performance and physical-release gates, see [v23 validation](OVERNIGHT-VALIDATION-V23.md).
