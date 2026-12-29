# 3.5-inch protected DotDock target — compile-only checkpoint

**Not flashed, not provisioned, not hardware-verified.** This supplements the verified 8 MB Heltec screenless bench branch; it is not a firmware release or authorization to change bootloader, partition layout, flash encryption settings, or eFuses.

- Board profile: lcdwiki_es3c35p, ESP32-S3 N16R8, 16 MB flash/8 MB PSRAM, 320×480 ST77922 RGB565, 80 MHz quad SPI. At ideal full 4-bit pixel throughput, a frame needs at least about 7.7 ms of wire time. Actual LCD DMA, bus and touch latency has not been measured.
- CPU 240 MHz. Confirmed final compile command uses -O2 for native DotDock Home/Scene/Calc, LVGL RGB565 SWAPPED, ESP display/touch; actual ESP32-S3 SIMD hooks remain enabled. The rest of Wisp stays at -Os. Global -O2 was rejected by an existing Lua/runtime GCC warning, not suppressed.
- App compiled 4,038,912 bytes. SHA-256: `659f5f6eb60c64810616230df850b5cca2ae9742353998e6e0df1f7aada34e7e`. Both standard app slots are 0x480000 bytes; ~14% (679,680 bytes) free. Standard partition binary SHA-256 `b36c4bd8a170942f37688a3bf5cee8c1420f32b52ae4949b9e56696c2f1c659a`. This is compile-only evidence; no binary is included in this target supplement.
- Final shared native renderer includes stable timer button, navigation optimization and authenticated view guard. The secure appliance build does **not** compile the public headless screen mirror, preventing private panel pixels from reaching that public transport.
- Secure panel runtime requires a verified existing dedicated hardware root, secure boot and an encrypted storage partition. These conditions have not been established on physical hardware. The standard storage partition is not marked encrypted; no security settings were changed.
- Standard board has dual app slots for a future signed OTA design. Current Heltec headless factory partition has no alternate app slot. Neither OTA nor secure provisioning is implemented/approved here.
- The current commissioned relay only allows public-information voice; private account content and actions are not permitted there. Separate supported private data transport/owner approval is required. Native panel mic/speaker are unverified. the original owner's paired owner browser remains the temporary microphone/speaker and dashboard surface.

## Source/rebuild scope

This target supplement applies on the verified `dotdock/verified-native-dec28` source branch at b8bdf0a351d698c7b54c6fffb98d2f6a25dbc97c, with the same current renderer/durable runtime. Toolchain ESP-IDF v6.0.3 / Xtensa 15.2.0. Use an isolated build with board `lcdwiki_es3c35p`, `DOTDOCK_CURRENT_RENDERER=ON`, `DOTDOCK_APPLIANCE_WIFI=ON`, `DOTDOCK_APPLIANCE_DURABLE=ON`; the secure app requires real site and dedicated root configuration as separate provisioning. Do not reuse an unverified security layout or write any image to hardware merely because the compilation succeeded.

## Physical acceptance after the display arrives

1. Verify board identity, panel/touch/audio paths, flash/RAM and partitions without altering protection.
2. Commission verified protected storage and the actual owner's private link using an approved secure provisioning plan. Persistent Wi-Fi and pairing must survive restart.
3. Measure native input-to-update and actual panel flush with a real screen; retest all tabs, timer, print cost, themes and reply/dashboard views.
4. Verify real microphone/speaker and signed-in owner voice, as permitted. Verify revoke, idle privacy, network loss and recovery.
5. Only after real acceptance, implement separately signed firmware updates, A/B rollback and protected Wi-Fi retention.
