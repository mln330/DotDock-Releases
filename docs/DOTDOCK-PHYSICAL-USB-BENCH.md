# Offline USB panel commissioning profile

**Test-only, not gift-ready/live pairing.** The same project and current
native renderer support an opt-in `DOTDOCK_PHYSICAL_USB_BENCH=ON` for the
LCDWiki ES3C35P (ESP32-S3 N16R8). The ordinary build leaves this OFF.
The flag requires the current renderer, exact target board, native
USB-Serial-JTAG console and PSRAM; the screenless profile is rejected.

This profile deliberately does not initialize the radio or admin HTTP
client/server, and replaces the generic serial-command reader with one
bounded direct USB frame parser. It does not pair to a Dot, send voice,
request an account credential, expose a listener, store ViewSpecs, or
allow arbitrary shell commands through the USB parser.

## Build and inspect

Follow the [clean physical build](DOTDOCK-PHYSICAL-RESPONSIVE-BENCH.md)
with the extra final option `-D DOTDOCK_PHYSICAL_USB_BENCH=ON`. Use a
different build directory from the ordinary offline/Wisp options. Keep
those firmware packages intact. No flash without exact board
identification, a complete private stock-flash backup and verification
and explicit authorization.

## Bench protocol

Connect the USB-C data port on an identified ES3C35P, not its UART header.
The helper accepts one public synthetic declarative ViewSpec <= 6144 bytes,
an opaque 32-hex ID and exact SHA-256. The same native schema rejects
invalid scenes. All UI work is posted to the existing single UI task.
The view is only admitted with the active 320×480 Home, not while a modal,
navigation animation or standby is active. PSRAM capacity is checked
before taking the actual native LVGL RGB888 snapshot; 460,800 bytes are
required for 153,600 pixels. The full image is hashed in RAM and not sent
over USB or retained. This is native renderer evidence, not display
readback or a claim that pixels were visible through the LCD.

Framing timeout: 5 s. Render deadline: 5 s; no late receipt, no retry of
request IDs (maximum eight per boot). Exact-ID cancellation replaces the
view with a neutral clearing card. Nonmatching cancellation is rejected.
The native panel receipt is distinct from a headless `VIRTUAL_COVERAGE`:

```
DDUSB1 ACK <request-id> <view-digest> NATIVE_SNAPSHOT 153600 <rgb888-sha256>
```

A confirmed local test operator may use the existing client with a public
sample file and the actual discovered USB port:

```sh
python firmware/headless/usb-bench-cli.py firmware/headless/usb-bench-sample.json --port COM7 --physical --cancel
```

Do not assume the device port is COM7. The matching trusted-host
commissioning helper mode is `qa_panel_one_request`; it passes only
public synthetic ViewSpec bytes and the opaque ID to this client,
requires the exact native snapshot receipt and does not substitute
another renderer. Remote subscription/owner authentication rules remain
unchanged. The normal firmware and voice path remain unpaired/offline.

## Mechanical and functional dry-fit

LCDWiki's [mechanical drawing](https://www.lcdwiki.com/res/ES3C35P/3.5inch_ESP32-S3_touch_Size.pdf#page=1)
agrees with the corrected 47.90 × 94.50 mm mounting pitch. The drawing
lists 10.50 mm overall board stack; the English spec table lists 10.00 mm.
Use the actual loose-seated board and exact intended USB-C plug; don't
tighten screws to close a gap. [Board documentation](https://www.lcdwiki.com/3.5inch_ESP32-S3_Display)
lists separate speaker SKUs and shared touch/codec I²C control. Test
touch/audio bare first, then in the enclosure. The USB profile proves
neither microphone nor speaker operation. Check the panel directly,
touch dashboard buttons and scroll, and verify clearance before fastening.

## Measured physical render resource receipt

With the newer offline panel firmware, add `--metrics` to the local USB
client to require exact matched timing and memory measurements for the same
request/digest as the native snapshot receipt. The ordinary client and
historical exact ACK remain compatible. The optional metrics line contains
elapsed microseconds inside the native UI task (validation, constructing the
view, refresh, LVGL snapshot and hashing), plus internal and PSRAM free and
largest contiguous block immediately before and after. These are actual
runtime board measurements **only after a physical run**; free-after excludes
the temporary snapshot allocation. They are not peak allocation, CPU
utilization, display readback, model latency or Wi-Fi/audio measurements.
The metrics line is sent before the ACK; missing, repeated, mismatched
or malformed metrics fail closed when explicitly required. No payload or
credentials are sent in the metrics receipt.

```sh
python firmware/headless/usb-bench-cli.py firmware/headless/usb-bench-sample.json --port COM7 --physical --metrics
```

Use an identified port, perform the empty-board dry fit first, and compare
several public synthetic dashboard shapes before claiming physical memory
headroom. No actual board has yet been flashed or measured.
