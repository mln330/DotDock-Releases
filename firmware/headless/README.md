# DotDock hardware headless mode

The normal firmware project accepts `DOTDOCK_HEADLESS=ON`. No fork, alternate
repository or duplicate UI: the config selects the display/input adapter and
minimal screenless profile, linking the **same** current native DotDock
Home, SceneView, calculator, palette, fonts, model and JSON implementation
used by the emulator and the verified display-board overlay. The physical LCD
and its board-manager/codec dependencies aren't initialized. The headless
profile is intentionally a bench target, not the shipping whole Wisp app:
the live owner-bound voice/request bridge still needs to be integrated.

## Build

Activate ESP-IDF v6.0.3 and run from `firmware/`. Do not reuse the physical
board sdkconfig, dependency lock, build directory or partition scheme.
For an identified ESP32-S3 8 MB no-PSRAM board:

```sh
idf.py -B build-headless-s3 -D DOTDOCK_HEADLESS=ON -D IDF_TARGET=esp32s3 \
  -D SDKCONFIG=build-headless-s3/sdkconfig \
  -D SDKCONFIG_DEFAULTS=headless/sdkconfig.defaults build
```

For an identified **original ESP32** with 4 MB, the intended profile is:

```sh
idf.py -B build-headless-esp32 -D DOTDOCK_HEADLESS=ON -D IDF_TARGET=esp32 \
  -D SDKCONFIG=build-headless-esp32/sdkconfig \
  -D 'SDKCONFIG_DEFAULTS=headless/sdkconfig.defaults;headless/sdkconfig.esp32.defaults' build
```

Confirm chip and flash size with read-only esptool identification first. The
original ESP32 target has not passed hardware acceptance; never flash an S3
image to an ESP32 or assume a listing's current variant equals your board.
Back up the spare board's entire existing flash and verify backup size/hash
before explicitly selecting and flashing a bench image. This profile changes
the partition map. It is not an OTA update and must not be flashed onto a
production Hosyond display. No automatic flashing.

## Test the actual screen

1. With the correct board booted and USB serial at 115200, use the random
   one-client WPA2 test network and temporary password printed on serial.
2. Connect your browser to that Wi-Fi, open `http://192.168.4.1`. The webpage
   receives 320x480 RGB565 pixel tiles from the real LVGL flush callback.
   It never runs the WASM or recreates the screen with HTML widgets. If Android
   switches to cellular because the local AP has no Internet, reconnect and
   choose to stay connected. The server admits only its exact AP destination
   (IPv4 or the exact IPv4-mapped IPv6 representation used by lwIP) and the
   exact Host header; it never admits arbitrary IPv6 or other interfaces.
3. Touch/click the displayed canvas: bounded touch down/move/up events reach
   the ESP32's native LVGL pointer driver. The browser validates full-frame
   coverage and rejects out-of-bounds, overlapping and truncated tiles.
4. Watch serial for frame time, internal free/low-water heap, largest block.
   The device uses a 320x12 RGB565 partial draw buffer (7,680 bytes) rather
   than an entire 307,200-byte framebuffer; TLS/Wi-Fi and actual rendering
   heap/runtime must still be physically measured.
5. For outbound networking, while USB is connected, close the serial monitor
   and use `python headless/wifi-join.py COMx` (select the verified port).
   Password is entered locally, never logged or stored in NVS. The STA
   credential is volatile; reset clears it. Reopen serial to check station
   connection. `--disconnect` disconnects the station. The web screen only
   accepts its own access-point IP even when STA is active; no Internet
   listener, NAT, port forwarding, remote command or authenticated data.

The AP HTTP interface is **bench-only**, with no real account/voice/secret
payload. A browser generally cannot access the microphone on a plain
`http://192.168.4.1` origin. A securely authorized HTTPS/localhost microphone
adapter or hardware mic is needed; do not bypass browser permission policy.
The genuine Dot event callback is a parallel engineering track. Keep voice
offline until exact owner binding and real signed callback verification
succeed; synthetic UI testing is not the same as a live NOVA conversation.

## Regression

From the repository root, Node 24 with the committed native v23 renderer:
```sh
node firmware/headless/tile-roundtrip-fixture.mjs
```
The real native capture passes the exact screen.html decoder with complete
and reversed tiles and rejects corrupt frames; this is host-side pixel
transport evidence, **not** an ESP32 runtime measurement.

### Build evidence (December 23)

Both exact no-PSRAM profiles cross-linked with ESP-IDF v6.0.3 and pinned
LVGL 9.5.0 / ArduinoJson 7.4.3, with the regular firmware dependency lock
unchanged. Application bytes: ESP32-S3 1,450,512 (35.7% of factory slot);
ESP32 1,461,008 (36.0%). Linked static DRAM data/bss: S3 20,348/25,360;
ESP32 17,450/27,024, including the verified 7,680-byte tile. These are
link-map values, not measured live Wi-Fi, render or TLS heap.
Application SHA-256:
- ESP32-S3: 2676a7ffe2f2c23fa07bdfeacf836bb2683ea112827e84460d73b41306d94d9f
- ESP32: 2c2ac0ba03045e08da28697b7033d38d1288d4e71c16ab2fc62a825db4868683

The exact generated flash arguments differ (S3 bootloader 0x0 and 8 MB;
ESP32 bootloader 0x1000 and 4 MB). Both require actual chip/flash detection
and backup before writing. Neither was flashed or physically benchmarked.

### Generic hardware dashboard bench

The hardware page also supports an optional local ViewSpec test panel.
This posts a bounded synthetic JSON ViewSpec through an AP-only,
CSRF-bound route to the **same native validator and SceneView** on the chip.
It is enabled only by the explicit headless bench compile option and cannot
make a model call or execute an external action. The regular physical display
build keeps the original live authorization gate and no synthetic account
status is initialized. Serial reports validation, render time and free heap.
Test only public sample information. Before/after a STA join, tap the display
and verify its AP stays reachable; if home Wi-Fi uses a different channel,
reconnect to the same board AP and reload before diagnosing a crash.

## USB ViewSpec bridge (experimental bench only)

Configure `-DDOTDOCK_HEADLESS=ON -DDOTDOCK_HEADLESS_USB_BRIDGE=ON` in a separate build. The existing one-client WPA2 AP remains available for `/` and the actual ESP32 `/frame`/touch viewer. USB mode is **AP only**, without a station interface or home-LAN/WAN listener. Existing HTTP `/view` rejects writes and the viewer hides the paste/render control. UART0 (115200, USB-to-UART bridge expected) accepts only bounded declarative public test ViewSpec bytes. No account, Site token, private data, microphone, or model transport is embedded. Native USB-JTAG versus UART0 port mapping is board-specific and must be physically verified.

Host: `python firmware/headless/usb-bench-cli.py firmware/headless/usb-bench-sample.json --port COM7`; machine integration accepts raw UTF-8 on stdin: `python firmware/headless/usb-bench-cli.py - --port COM7 --id <32-lowercase-hex> --receipt-json --timeout 15`. The JSON receipt appears only for an exact request ID, SHA-256 digest and 153600 virtual-pixel coverage ACK, no serial logs. No physical-panel proof or actual Dot response is implied. `--cancel` human mode clears the accepted view. No auto-resend on ambiguity. At most eight distinct valid-digest requests per boot; repeated IDs fail closed. Frame ≤6144 bytes, absolute 5s framing timeout; a partial frame requires a newline reset before a fresh request. Queue work is serialized onto HTTPD's sole LVGL task. A render timeout suppresses ACK and may require explicit clear/reboot; it cannot recall work already run. ViewSpec must validate natively; use public/synthetic fixtures only (no title/ID restriction). USB errors do not expose input/secret text.

Offline checks: `g++ -std=c++20 firmware/headless/usb-bench-fixture.cpp -o /tmp/dd-usb-parser && /tmp/dd-usb-parser`; `python firmware/headless/usb-bench-cli-fixture.py` (fake port only). Do not flash until exact chip/flash/backup/USB path verified by owner. No live Site call or USB port opened in offline tests.

### Request-bound screenless runtime measurement
With the metrics-enabled target image, add `--metrics` to require a
`DDUSB1 VIRTUAL_METRICS` line with the same request ID and payload digest
before the existing virtual-coverage ACK. Its seven integers are wall
microseconds for the native validation/build/refresh/full virtual coverage,
internal 8-bit free/largest/boot-minimum free heap before, and the same
three figures after. Boot minimum is a lifetime low-water counter, not
per-request peak memory; Wi-Fi/HTTPD and other tasks remain active.
This is real device instrumentation only after it executes on a chip,
not CPU utilization, LCD readback, provider/audio or end-to-end latency.
The older host mode still accepts coverage only. The `--physical --metrics`
mode uses its distinct native-panel receipt; neither mode accepts the
other's metrics or ACK.

### Optional home Wi-Fi viewer (public bench only)
Add `-DDOTDOCK_HEADLESS_USB_BRIDGE=ON -DDOTDOCK_HEADLESS_LAN_BENCH=ON`
to the S3 headless configure step. The default USB bridge is unchanged and
AP-only. In the optional build, join its temporary one-client WPA2 setup
network, visit its existing viewer, and use Home Wi-Fi to submit SSID and
password to the board itself. Rejoin setup Wi-Fi if the channel changes;
use Check connection to copy the temporary viewer link, return to home
Wi-Fi, then open the link. The board uses RAM-only Wi-Fi credentials and
a random per-boot viewer token; reset removes access. The LAN HTTP interface
requires the exact station address and Host, same non-overlapping private
subnet, valid token, and matching Origin for touch. The setup endpoint is
AP-only. A separate token is supplied in the LAN URL fragment rather than
embedded in the LAN page or HTTP URL. No router or port forwarding changes.

LAN HTTP is **not a secure account transport**: use only public or synthetic
dashboards over the USB bench. Do not send account data, voice, or credentials
(other than local AP-only Wi-Fi provisioning) through it. The viewer token
limits accidental access, not an attacker observing plain HTTP. Production
pairing and authenticated TLS transport are separate release gates.

### USB provisioning while away from home
The optional LAN bench also accepts a bounded digest-checked USB Wi-Fi setup
command on its existing UART. Run `python firmware/headless/wifi-usb-setup.py COMx`
in a local or remote-desktop console on the computer physically connected
to the spare ESP32. Enter your network name and password at the prompts
(password input is hidden, not passed via command-line or saved). The utility
waits for a correlated command ACK and an actual DHCP-ready status before
printing the local temporary viewer URL. The computer stays on its own
Wi-Fi network. Only the LAN-enabled bench accepts these USB commands; the
default bridge and physical firmware do not. No account data, live speech,
Internet listener, router change, or persistent Wi-Fi storage.
