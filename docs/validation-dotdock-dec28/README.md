# DotDock hardware acceptance checkpoint — December 28, 2026

## Tested configuration

- Connected bench: ESP32-S3 Heltec, 8 MB flash, no color LCD, USB COM3.
- App image: 1,935,888 bytes, SHA-256 `c0e573839cc3eca1c4c10ac854ac88b74acdfa3b297a4dc98e0be9f72265667d`, independently verified on the physical board. App offset 0x10000; partition data unchanged, 52% app-slot headroom.
- Build: ESP-IDF v6.0.3, Xtensa ESP 15.2.0; CPU 240 MHz, performance optimization, ESP32-S3 SIMD RGB565 draw. ArduinoJson 7.4.3 and LVGL 9.5.0 locked by the source.
- Existing owner-only web companion: a privately provisioned Site; no owner URL is embedded in this public source. The owner-private UI holds account data only within authenticated owner boundaries. Never use the public bench profile for private account data or external actions.

## Results

| Area | Result |
| --- | --- |
| Wi-Fi and owner pairing | Persisted across app-only reflashes and reboot; no repeated Wi-Fi entry. |
| Native Home, Apps, Inbox, Setup | 20 final taps and 4 distinct navigation views on the physical board. |
| Native press-to-feedback | Median 3.3 ms, p95 7.8 ms, max 7.9 ms. |
| Native release-to-redraw | Median 133.7 ms, p95 162.4 ms, max 162.6 ms. |
| Secure cloud mirror | Real physical frames accepted, four normal tab round trips ~2.9–4.1 s vs ~6.5–7.0 s before transport optimization. The raw LAN frame was ~1.0–1.3 s; this is separate from native redraw. |
| Browser local rendering | Shared native LVGL WASM ~3–7 ms nav in isolated fixture. |
| Native local apps | Print cost +25/-25 exact hash restoration; timer stop held across a one-second tick and stable after stop; light/dark exact theme restoration; connection details and Home return. |
| Actual voice pipeline | Six genuine automatic callback round trips with fixed prerecorded public questions; actual physical ESP32-originated request, off-phone Whisper recognition, newly generated NOVA response, encrypted hardware render and exact render acknowledgement, answer PCM/WAV verification. Final physical reply sequence 9. |
| Last response | Physical Apps -> Last response reopened the exact same native frame and sequence, then Home/Talk returned. |
| Browser capture and errors | Actual Chromium prerecorded WebAudio media stream/worklet and actual WebCrypto capture fixture; actual shared-WASM tests for normal flow, permission denial (no request), lost upload (no duplicate), stale reply rejection, status read retry, timer tick and expiration. |
| Native host fixtures | RGB565 bounded frame codec, HMAC transport, AES-GCM sealed-store, exact pairing proof/voice ID and replay rejection passed. |
| Owner dashboard | Private authenticated owner status response verified; details omitted from public audit. |

## What is not verified / not supported by this test configuration

- Real Android microphone and signed-in owner browser session have not been independently exercised. Browser media tests used prerecorded synthetic questions. The actual display LCD, panel bus and physical speaker/microphone are absent.
- NOVA voice currently supports public-information questions only through the commissioned link. Unrestricted private connected-app information and actions are not enabled. The existing safe work-only dashboard is distinct from the physical public bench.
- The Heltec public test profile is not a production privacy configuration; no private account content is allowed in its raw LAN/USB viewer. Production 3.5-inch hardware needs verified protected storage and secure provisioning. Do not burn eFuses or alter boot/partition layout without separate approval.
- Final actual voice reply latency was about 46 seconds from upload event to hardware mirror, substantially slower than local UI. This is principally orchestration/network, not button handling; a live user question must be measured independently.
- OTA is deferred until acceptance and target hardware security are established. GitHub remote publication of this native branch was not verified.

## Rebuild

Use an isolated checkout and the official locked ESP-IDF toolchain. Replace the origin placeholder with an approved exact HTTPS Site address for public-information commissioning only. Omit that option for an unconfigured, fail-closed build. The saved config is for the 8 MB Heltec bench only.

```sh
. /path/to/esp-idf/export.sh
mkdir -p /path/to/isolated-build
cp docs/validation-dotdock-dec28/heltec-idf6.0.3.config /path/to/isolated-build/sdkconfig
cd firmware
idf.py -B /path/to/isolated-build -D DOTDOCK_HEADLESS=ON \
  -D DOTDOCK_HEADLESS_USB_BRIDGE=ON -D DOTDOCK_HEADLESS_LAN_BENCH=ON \
  -D DOTDOCK_HEADLESS_MAILBOX_QA=ON -D DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST=ON \
  -D DOTDOCK_HEADLESS_RELAY_ORIGIN="${APPROVED_OWNER_SITE_ORIGIN}" \
  -D IDF_TARGET=esp32s3 -D SDKCONFIG=/path/to/isolated-build/sdkconfig \
  -D SDKCONFIG_DEFAULTS=headless/sdkconfig.defaults reconfigure
cmake --build /path/to/isolated-build --parallel 8
```

Only flash the app offset after verifying the actual hardware/partition, authorization, and backup. This checkpoint contains no Wi-Fi credentials, real device keys, account secrets, or provider callback credentials.
