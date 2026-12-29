# DotDock Day 1 development track

Private local branch `prototype-development`, upstream Wisp commit `7eb1b1da56f2c68d94d4e1afbd21a8171576ef63`. Apache-2.0; see root LICENSE and THIRD_PARTY_NOTICES.md. Plain Wisp and its TTS compatibility work remain separate. Nothing pushed, published or flashed.

This is an experimental native shell and device protocol prototype, **not a production-ready Dot-connected release**. Production firmware deliberately boots unpaired, rejects voice routing and never silently sends personal requests to the Wisp model. Local scenes, settings/admin and explicit App Studio are retained. No account/session/OAuth credentials belong on the ESP32. No credentials are provisioned by this prototype. Device storage, owner-bound pairing/revocation and the Site access credential boundary need security review before enabling transport.

## Run the actual native portrait UI

With CMake >=3.24, Ninja, SDL2 development headers, libcurl/zlib and a C++20 compiler:

```sh
cmake -S simulator -B build/sim -G Ninja -DDOTDOCK_SYNTHETIC_DEMO=ON
cmake --build build/sim --target wisp_sim dotdock_test dotdock_voice_test dotdock_wire -j2
build/sim/wisp_sim --shape rect --panel lcd --http-port 0
```

320x480 native portrait. Tap Preview today brief, tap Confirm synthetic request, observe Accepted / waiting for Dot, then Response ready; tap Reveal. Demo uses a fixed fixture clock and no network. Private text hides after 30 seconds. Synthetic mode is a host-only option and never enabled by firmware CMake.

For automated touch replay, add `--headless --tap 160,368@1000 --tap 160,368@1800 --tap 160,368@4900 --exit-after-ms 5700 --screenshot reply.png`. Use `SDL_AUDIODRIVER=dummy` on a server. Set `-DDOTDOCK_SYNTHETIC_DEMO=OFF` to inspect the production unpaired view.

## Validate

```sh
ctest --test-dir build/sim -R '^(DotDock|DotDockTransport|DotDockVoiceTest|Vm\.|RunLua\.|PatchBatch|Reactive|Schema)' --output-on-failure
python tools/check_layering.py
python dotdock/test_local_apps.py build/sim/wisp_sim
node dotdock/test_relay_interop.mjs "$PWD/build/sim/dotdock_wire" /path/to/relay/worker-source.mjs /path/to/relay/offline-fixture.mjs
```

Local app test uses only localhost synthetic model replies, normal CLI pairing/upload/open and on-screen clicks. The personal voice entry is separately checked to reject requests; explicit App Studio can still call local scene tools. The relay test uses the independently supplied exact Worker, in memory, with no HTTP network. All credentials in those fixtures are synthetic strings.

## Protocol and integration boundaries

`Session` is owned by one UI thread. The `Relay` blocking HTTPS primitive belongs on a worker; UI results must be posted through UiRuntime. **The production worker/pairing lifecycle is intentionally not wired.** Confirmed v1 today_brief JSON is compatible with the relay; ISO UTC timestamps, 256-byte text, 64-character request IDs, typed non-executable text/status/metric cards, strict privacy, correlation/dedup, expiry and bounded parsing. Rendering uses plain LVGL label text: no links, markup, remote Lua, hardware controls or remote app execution. A future security-reviewed fixed card template contract must replace the synthetic generic text fixture before Christmas activation.

Transport has two scoped headers for the earlier v1 private-Site gate: a Site service token and a per-device token. Neither is a ChatGPT user/session/OAuth token, and neither is loaded in this build. **Do not enable this adapter until the owner approves the final purpose-specific credential design**; the latest pairing design may move the Site gate off-device. No pairing secret, access token or personal account data is included.

No prompt is persisted. Reboot resets the prototype to unpaired/empty rather than restoring uncertain authorization. Durable owner+pairing-generation binding, revocation, quotas, inbox cursor/cache/ack recovery, real Dot activation/latency and TTS integration remain gates. `speech_failed()` only demonstrates retained readable text at the state-model level; it is not an actual device audio test.

## Firmware and rollback

Use ESP-IDF 6.0.3, board lcdwiki_es3c35p, ESP32-S3 N16R8 with native portrait. Activate IDF, then run `bash dotdock/build_firmware.sh`. Dependency lock is the separately verified board-specific lock. Do not use simulator demo config for firmware.

No flash has been performed. The candidate only demonstrates a buildable shell and is not a replacement for the fallback gift. When hardware arrives, keep one board stock. Before any flash, identify flash/PSRAM, back up the board and record serial/partition information. After explicit selection, follow the baseline Wisp setup's board-specific flash command, using only one complete matching image. Roll back with the preserved plain Wisp merged image and matching assets/configuration; never mix binary/partition/font sets. Physical display, touch/wake, microphone, speaker, SD, RAM budgets, Wi-Fi/TLS and recovery require real boards.

## Day 1 measured result

153 selected C++ tests passed, including the actual VM/Lua sandbox suites, plus three CLI app flows and the cross-language actual Worker fixture round trip. ESP32 firmware compiles: application 0x3a4d00 bytes in a 0x480000 partition, 19% free. The production view and normal SDL windowed entry point were exercised with dummy video/audio on the cloud machine. The rendered screenshots are actual LVGL output.

QEMU 9.2.2 supports ESP32-S3, but this environment's pinned emulator crashed with signal 11 before boot output on both 8M and the IDF-default 32M PSRAM models. This does not establish a firmware defect or a successful boot. No board driver, physical RAM/audio/touch/TLS or live Dot acceptance claim is made.

Full upstream CI was not run. The initial all-target host build exhausted memory at -j8; focused targets rebuilt successfully at -j2. The available formatter is clang-format 18.1.8, while upstream CI pins 23.1.3, so pinned formatting CI remains unverified. Target reconfigure emits existing ESP-IDF Kconfig deprecation notes; final new DotDock sources compile without the initial unused-demo-helper warning.
