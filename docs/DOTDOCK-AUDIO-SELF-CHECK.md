# Physical microphone and speaker self-check

The upstream Wisp Settings → Diagnostics self-check has a local record/play
test. It records three seconds of mono 16 kHz microphone input, closes the
input, and plays that recording through the speaker. The diagnostic is
explicitly started by the person at the screen; it is not the Dot connection,
speech recognition, or an always-listening mode.

Before this correction, a device that returned zero frames partway through a
read could cause the rest of an uninitialized allocation to be played, and a
zero-frame speaker write could still report success. The updated transfer
requires exactly 48,000 frames, allows valid positive partial transfers, rejects
zero or impossible counts and propagates device errors. The temporary recording
buffer is initialized and overwritten before release on success or failure.
This does not imply that all codec/DMA buffers are securely erased; no raw
recording is exported by the diagnostic.

Run the standalone host contract fixture with:
```sh
g++ -std=c++20 -Wall -Wextra -Werror -O2 \
  -Icomponents/wisp_app/src -Icomponents/wisp_base/include \
  tests/app/loopback_transfer_fixture.cpp -o /tmp/loopback-transfer-fixture
/tmp/loopback-transfer-fixture
```

It is also registered as a CTest. The optimized and UBSan standalone tests
passed on December 24, 2026; the exact ESP32-S3 translation unit compiled.
These are software tests, not actual microphone, speaker, acoustic volume,
CPU, or hardware timing measurements.

When the actual ES3C35P arrives, test the bare board before assembly. Identify
its stock flash and preserve a verified original backup before any explicitly
approved firmware change. Use the built-in local recording test in a suitable
profile only after confirming the actual diagnostics screen is accessible; do
not assume the DotDock renderer exposes the upstream UI. Speak a short benign
phrase and listen for the same phrase without clipping. A software completion
status is not proof the sound was audible, or a guarantee that the microphone
works. No relay, model call, internet, or personal credentials are necessary
for this test. Keep ordinary DotDock voice disabled until its actual secure
pairing and full speech-to-display flow are verified.
