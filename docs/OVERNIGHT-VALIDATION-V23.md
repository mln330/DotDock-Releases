# v23 reproducible evidence and device release gates

This is a verification record, not a device release or a production sign-off.

- Exact browser LVGL render artifact: `browser/dist/dotdock-renderer-v23.{mjs,wasm}`.
- Exact source hash manifest and cross-link log: [validation-v23](validation-v23/). The incremental ESP32-S3 link rebuilt the four ABI-dependent translation units and calculator, then converted the linked ELF with esptool. App: 4,133,104 bytes; actual board table has two 4,718,592-byte OTA slots. Remaining 585,488 bytes (12.408%). Static IRAM 94,159 bytes, DRAM data 20,916 and BSS 25,000 bytes. These are static section measurements, not free runtime heap or CPU.
- 48/48 general synthetic dashboards rendered (24 designs in each theme). 512 view replacements passed; malformed inputs failed closed. 35 line-chart schema rejections agreed between the native and relay validators.
- New extended line-chart stress: 2,000 replacements, including maximum-size eight-line-chart compositions, drags and returns home. 1,988 measured post-warmup presentations: host median 5.23 ms, P95 12.841 ms, max 149.598 ms; WASM linear-memory capacity stayed 18,153,472 bytes, zero network calls. See [machine-readable receipt](validation-v23/line-chart-extended-2000.json). No network/model/device latency is measured here.
- Prior exact v22 general soak: 20,000 replacements, no failure or growth in WASM allocation. These workloads are synthetic and contain no owner data.

## Independently check the recorded source and flash-table fit

From the repository root:

```sh
(cd dotdock && sha256sum -c ../docs/validation-v23/native-source-SHA256SUMS)
sha256sum -c docs/validation-v23/browser-and-board-SHA256SUMS
python dotdock/hardware-qa/verify_v23_evidence.py
python -m unittest discover -s dotdock/hardware-qa -p 'test_*.py'
```

The verifier checks file hashes, the current repository's actual 16 MiB partition table and both OTA slot margins, and the committed regression/soak relationships. It does not connect to a device, inspect credentials, flash, or automatically certify readiness. It fails if the evidence or artifact changes. The linked target ELF, map and app are not distributed in this repo. The overnight repeat link reproduced all three recorded hashes; the matching assets were assembled into an offline bench image and independently checked. See [bench image evidence and reproduction](DOTDOCK-BENCH-IMAGE.md). Do not use the stock base-build merged image as a v23 firmware install.

## First physical acceptance

1. Confirm the actual board model/revision, flash, PSRAM, USB serial connection, matching speaker and enclosure fit. Back up the stock firmware locally and privately.
2. Establish a complete board-matched rollback image before testing any firmware. No forced downgrade, chip-security bypass or mismatched partition assets.
3. On the actual board, check unpaired boot and touch alignment, display colors, brightness, standby, and real audio playback and recording. Run the physical WISP_PERF procedure in [hardware QA](../dotdock/hardware-qa/README.md) and capture the measured heap and stack reserve before and during workloads.
4. Keep the experimental device unpaired from a real Dot until reusable secure owner pairing, revocation and native live transport are implemented and audited. A private browser demonstration is not physical pairing.

Current physical boot, CPU, heap fragmentation, mic/speaker, Wi-Fi, audio/transport concurrency and independent owner commissioning are **not measured**. A physical device remains necessary for acceptance.
