# v24 browser renderer from exact native source

Source: be83ade8a9072862150f1968db9ee059898399fc. Clean portable Emscripten
7.0.5 Release build, official SDK release tag and compiler
8a4769663e53a3b44b1da03809cb079b45e032a4; 543 steps. Pinned ESP-IDF managed
LVGL and ArduinoJson sources; no source substitutions. See
[testing](../DOTDOCK-TESTING.md) for the portable build.

- mjs SHA-256 40bfff1f691f9f468018f6524829f35f15a8230a4e93fc3379935afe5a4bd851
- wasm SHA-256 c1a8b09c6fa2d7543ca27bfabf731f07f22a54495395dc006ed19355acaa06af
- Actual v23 vs v24 native 320x480 frame captures: [old clipped row](v23-clipped.png),
  [new dark](dark.png), [new light](light.png). Full values visible after
  real native touch scroll. No per-dashboard special cases.
- Nine copied native UI and microphone-control fixture modules passed; real
  browser entry-point fixtures passed (synthetic recognition/status/relay).
  512 replacements, 24 unique dashboard designs in both themes, no failure
  or network calls. 84 native line-chart cycles, 35 malformed rejects and
  no growth after warm-up. Host WASM only, not ESP32 runtime measurements.
- Prior Site worker route/authentication logic retained byte-identically;
  only embedded assets block changed. Anonymous asset request rejected in
  local worker tests, synthetic authorized asset receipts match hashes,
  live remains disabled. Real owner handset microphone, hardware, and
  permanent pairing still unverified.

To reproduce the row capture:
```sh
node dotdock/current-renderer/responsive-wasm.mjs \
  "$PWD/browser/dist/dotdock-renderer-v24.mjs" /tmp/dotdock-resp
```

This emits raw RGBA 320x480 files before and after touch scrolling for both themes.
The Site's native host fixture remains separate from the earlier event audit,
which specifically checks the archived v23 exact receipt; do not substitute
v24 for historical evidence.
