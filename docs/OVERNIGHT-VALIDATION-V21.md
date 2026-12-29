# Independent overnight validation: DotDock v21

Scope: private, offline engineering QA for the exact baseline v21 C++/LVGL renderer and its ESP32-S3 target. This is not release approval and no model, account, service or physical device was contacted. All dashboard data are synthetic and generated from a fixed seed, not live information.

## Native target link and flash budget

Pinned ESP-IDF v6.0.3 ESP32-S3 toolchain and existing build configuration for LCDWiki ES3C35P (16MB QSPI flash, 8MB octal PSRAM, 240MHz CPU, 80MHz PSRAM). Ninja's recorded dependencies identified every old compilation unit including changed home/scene headers; all four rebuilt against v21 headers (home, shell, dotdock_home and dotdock_scene), together with new calculator source. Replaced just those members in an isolated copy of the original library and used original link command, redirecting map and ELF outputs. No source or objects in prior firmware workspace modified.

| Measure | Previous target build | Linked v21 | Delta |
|---|---:|---:|---:|
| Actual executable app image (esptool elf2image, matching board flags) | 4,017,216 B | 4,098,864 B | +81,648 B |
| Flash .text | 2,698,888 | 2,728,516 | +29,628 |
| Flash .rodata | 1,201,640 | 1,253,656 | +52,016 |
| IRAM .text | 94,159 | 94,159 | 0 |
| Internal DRAM .data | 20,916 | 20,916 | 0 |
| Internal DRAM .bss | 25,000 | 25,000 | 0 |

4,718,592-byte OTA slot leaves 619,728 B (13.13%) for v21; exact linked target and esptool conversion passed. Incremental target link using pinned existing SDK/dependency build, not a fresh clean SDK build. ELF and map compressed outside version control; target-link.log, target-image.log and target-SHA256SUMS preserve evidence, not distributable firmware.

**Important:** v21 non-demo firmware deliberately rejects show_view and ptt_view unless DOTDOCK_SYNTHETIC_DEMO was compiled. Physical Home integration starts/refreshes shell only. Browser relay/owner integration is not thereby activated on firmware. Do not flash experimental link as production/live assistant, and do not enable synthetic flag to bypass authorization. Physical flash, secure per-owner pairing, authenticated device transport, Wi-Fi, real microphone and speaker, audio capture/concurrency, NVS persistence, display DMA/flush, wake/touch behavior and actual runtime measurements remain acceptance gates.

## Generic dashboards

dashboard-soak.mjs exercises actual compiled C++ LVGL 320×480 RGB565 WASM (not screenshots fabricated in HTML) together with strict relay ViewSpec validator. 24 varied compositions (greenhouse, theater, sleep, pet, astronomy, travel, books, music, workshop, electricity, cooking, garden, inventory, budget, cycling, weather, sports, focus, water, long labels, nesting, expandable details, zero/max chart and max composition) all accepted and rendered in both light/dark themes (48/48).
- 512 consecutive view replacements, zero failures, no network/model calls.
- 14 invalid object cases rejected in both layers: invalid chart bounds/types, unsupported action/version/icon/line graph, unknown key, title length, malformed chart, links, HTML; duplicate raw member also rejected natively. Relay object validator cannot detect duplicate JSON members after parsing, so explicitly not proof of relay duplicate-wire rejection.
- Warm host WASM request-to-frame p50 6.43ms, p95 12.94ms, p99 27.78ms, max 105.95ms (496 measured cycles after warmup); combines JSON normalization, widget construction and host rendering only. Host linear-memory allocated capacity stable at 18,087,936 bytes despite 512 replacements. This is not live memory consumption, proof of no leaks, model latency, or ESP32 memory/timing; host process RSS fluctuated with browser/Node allocations.
- Fixed-seed inputs and all 48 pixel hashes in captures/cases.json and captures/receipt.json. PNG previews reflect actual captured native pixels.

## Rendering defect and isolated fix

Visual review found ordinary U+00B7 middle-dot separators displaying square missing glyphs in chart labels. Current Jost fonts had only ASCII; fallback Montserrat did not cover separator. New font-patch/jost-fonts.inc and font-patch/make-fonts.py append 57 selected common Latin punctuation/accent/math glyphs in sparse cmap while preserving original ASCII bitmap and line/baseline metrics. Retain SIL OFL. Regenerate with verified font folder and original Jost 400/700 weights:

    python make-fonts.py --font-dir /path/to/Jost --output jost-fonts.inc

font-patch/font-source-SHA256SUMS records source font checksums. Specific supported subset, not universal Unicode; arbitrary unrecognized glyphs remain possible. Model guidance should prefer supported glyph set, plain ASCII for arbitrary non-English/emoji data until future font fallback coverage tested.

Isolated patched WASM: 48/48 generated views; 256 replacements and 15 invalid payload checks; 26 unaffected screenshots byte-identical, 22 chart screenshots improved (middle dot replaced tofu). Paired actual native image comparison at font-patch/before-after.png. Additional 12 native touch interactions: 5 long dashboards per theme scrolled to bottom, clamped and returned to original content; expandable details opened/closed in both themes. Clock/header excluded from frame comparisons to avoid elapsed demo virtual clock effect. Actual patched ESP32 home object compiled: read-only/code contribution +29,686 bytes, internal .data/.bss unchanged. Suggests ~4.13 MB image and ~590 KB remaining before combining other improvements; final combined firmware must be linked and size measured.

## Hardware performance acceptance (still required)

Device uses custom LVGL memory hooks with PSRAM-first allocation and internal RAM fallback, unlike host WASM allocation strategy. Nominal 8MB PSRAM and 512KB SRAM don't establish available heap. Use Wisp's existing mem ESP serial console command and lv_heap_bytes()/lv_heap_internal_bytes() diagnostics. Existing upstream provisional floors (from different board; validate on this one):
- Idle internal free ≥60 KiB and largest ≥20 KiB.
- Worst exercised concurrent path internal free ≥40 KiB and largest ≥16 KiB; serialize TLS handshakes.
- Actual free PSRAM/minimum free, free internal/largest block and task stack low-water marks at boot, after maximum view, after 1000 replacement cycles, while real Wi-Fi/TLS reconnect, recording and audio playback, after OTA update/restart. Compare delta rather than relying on static map. Failure to allocate, watchdog, reset, unexpected internal fallback or creeping heap consumption blocks release; no credentials printed.
- Track on-device esp_timer microseconds for schema parse/normalization, widget render, first flush completion, touch-to-paint. Separate network request/ack, Dot execution, STT, and final display phases; sample p50/p95/p99 local render and actual cloud roundtrip. Goal p95 local view construction + first paint ≤200ms on hardware for normal views, measured under concurrency; no claim goal met. Upstream board bring-up documented ~15fps screen and prior touch/standby wake caveats; full WASM framebuffer performance isn't physical transport performance.
- Current ESP32 config has FreeRTOS runtime stats disabled; enable diagnostic build only if needed and compare overhead, or time tasks via monotonic timestamps. Do not infer utilization from host CPU or cross-link sections.

## Next high-value UI improvements

1. Compact ranked horizontal charts / sparklines to fit more than three samples in portrait, with actual units/raw labels as data and explicit normalized scales (v21 bar points are only bounded integers 0–100). Current bars accept 8 samples but require scrolling and do not print numeric values separately; line/pie chart requests are correctly rejected by both validators until bounded shared schema exists. Add real bounded charts with shared validator parity, axis scale handling, zero/signed/flat series tests: no arbitrary SVG/scripts.
2. Row labels can truncate on longer input (Tomorrow morning/afternoon). Wrap/bounded adaptive labels and numeric columns, with full-value detail on tap, instead of hiding disambiguating text. Long generated view title currently ellipsizes; provide wrapped title or full detail, preserving fixed navigation.
3. Status snapshots should have semantic digest and no re-render on unchanged content, display update freshness and retain scroll position; keep read-only transport polling independent of model calls. Only render when dirty; throttle clock/avatar updates, consolidate repeated allocations at high frequency and benchmark before optimizing.
4. Add capability negotiation, hardware-bounded payload dimensions and renderer proof before exposing new chart kinds through relay. Secure non-demo owner pairing/dynamic view handoff is higher priority than additional chart varieties.

## Reproduction

    node dashboard-soak.mjs /path/to/dotdock-renderer.mjs /path/to/generic-worker.mjs ./qa-captures 512
    node interaction-probe.mjs /path/to/dotdock-renderer.mjs ./qa-captures/cases.json ./interaction-captures
    python verify-target-link.py --build /path/to/firmware/build-dotdock --overlay /path/to/latest-native-overlay --calc /path/to/dotdock_calc.cpp --output ./isolated-target

Last command requires installed pinned target toolchain and existing valid CMake/Ninja link against same components. Writes only isolated output, detects ABI dependents, rebuilds all and links using original target libraries. Do not use existing target artifact to claim final future combined build passed. Actual model answers, end-to-end cloud latency, production secure pairing and physical hardware deliberately untested by suite.

Existing board diagnostic path: collect WISP_PERF JSON emitted every 5 seconds (fps, UI timer-handler wall-time share, average display-flush latency per stripe, frame count, internal/large free heap); run mem and bench scroll 10 using hardware diagnostics or actual long generated view. WISP_PERF's cpu is not total chip utilization; it includes blocking flushes. Use FreeRTOS task runtime diagnostics to measure actual CPU if needed. The prior upstream planning target of no more than 80% of an OTA slot is already exceeded by v21's 86.87%; while link fits, margin is tighter than ideal for future growth. Preserve both OTA slots and avoid shrinking fonts/partitions or enabling a larger flash target without exact board validation.
