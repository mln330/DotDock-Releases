# Overnight v22 validation

The v22 candidate uses the same C++ LVGL rendering code for the browser and the target build overlay. This validates the screen renderer, not a physical ESP32 emulator or secure account pairing. All test content is synthetic.

- Native Activity: bounded active/blocked list, separate recent completed tab, details, dark/light, full touch drag, 12 active and 8 completed, refresh and scroll position, expiry/clear. Backward-compatible receipt, owner isolation, invalid payload rejection and encrypted SQLite storage.
- Clean portable Emscripten CMake build: 543 steps for v21; rebuilt modified sources for v22. Actual Activity, long touch, details, report, and theme fixtures all passed.
- Generic dashboard tests: 24 seeded dashboard designs × both themes = 48 successful renders, 512 successive replacement operations, zero failures and zero network calls. 15 invalid payload tests rejected by native code (14 invalid parsed objects rejected by relay; duplicate raw-member test applies only to native parser).
- Common punctuation and accents: 57 additional glyphs, stable prior ASCII line metrics; fixed visible missing middle-dot glyph in chart labels.
- Browser status: same authenticated receipt does not trigger repeated native parsing/redraws; absolute expiration, no memory persisted to browser storage, no model call. 100 repeat deliveries -> 1 application, plus expiry; five deterministic tests and native browser entry-point test passed. Voice rehearsal arbitrary question, matching validated render and ACK passed against synthetic service only.
- Host WASM whole-view latency (496 measured cycles after warm-up): p50 5.91 ms, p95 11.01 ms, max 58.51 ms. Allocated WASM linear memory capacity unchanged at 18,153,472 bytes through soak. These measurements do not establish ESP32 CPU time or heap usage and exclude model/relay latency.
- Actual v21 target cross-link and conversion measured 4,098,864 bytes in 4,718,592-byte OTA slot; v22 exact combined cross-link and esptool conversion passed: 4,130,432 bytes (87.535% of slot), 588,160 bytes remaining (12.465%). Flash .text 2,730,240 B; .rodata 1,283,496 B; internal DRAM .data 20,916 B, .bss 25,000 B unchanged versus v21. IRAM .text 94,159 B unchanged. App SHA256 53ff60e1bbcb7e61f50c2b138ffd29e4f5be1d347a616b2f03b67e9995564972. This is an incremental ABI-safe target link using pinned ESP-IDF SDK and original dependencies, not a clean target build. Original aspirational 80% slot budget is exceeded, so prefer compact future changes and measure each linked image. Physical audio, Wi-Fi, runtime heap, stack, draw/flush and secure pairing must be tested on real hardware. No experimental binary is approved for live use.

To reproduce: build the current renderer using portable CMake described in [testing](DOTDOCK-TESTING.md), use the actual output mjs/wasm in the local fixtures, and run:

```sh
node dotdock/current-renderer/dashboard-soak.mjs build/dotdock-wasm/dotdock-renderer.mjs browser/unified-lab/generic-worker.mjs /tmp/dotdock-qa 512
cd browser
node unified-lab/activity-status-fixture.mjs
node unified-lab/status-ui-fixture.mjs
node unified-lab/ui-fixture.mjs
node --test unified-lab/status-delivery.test.mjs
```

### Extended overnight stress test

The exact shipped v22 C++/WASM artifact completed 20,000 replacement iterations, no failures and no model/network calls. 19,984 post-warmup samples: host p50 6.93 ms, p95 14.80 ms, p99 23.04 ms, max 164.72 ms. Allocated linear-memory capacity stayed 18,153,472 bytes. See [machine-readable result](validation-v22/dashboard-long-soak.json). This says nothing definitive about physical ESP32 runtime heap or end-to-end voice latency.
