# Exact v23 offline bench image

**This is a bench candidate, not a connected-Dot release. Do not flash before identifying the physical board and creating a stock backup.** It is suitable only for the LCDWiki ES3C35P ESP32-S3 N16R8 target after the actual model/revision, flash/PSRAM, recovery path and permission to write have been confirmed. It cannot commission or talk to another owner's Dot yet.

## What was verified

The pinned v6.0.3 incremental link was repeated; both ELF and map SHA-256 matched the earlier v23 evidence exactly. Using **all** IDF esptool flags (including the ELF hash offset and MMU page size) reproduced the exact 4,133,104-byte app SHA. The 16 MiB merged image was then assembled from this app and the matching original build's bootloader, partition table, OTA data initialization, fonts and glyph assets. The ESP32-S3 app and bootloader image checksums and validation hashes passed. The binary partition table decoded successfully and matched the documented partition layout. Each of six component byte ranges matches its original source, and every gap/tail outside those ranges is erased (0xff), including NVS, unused OTA slot and storage.

This image was built from source; it is not a copy of an existing device. A targeted scan found no matches for known owner-specific values or common token patterns, which is not a comprehensive secret audit. Neither the published private Site nor owner data is embedded. No ESP32 was connected, erased, flashed or booted.

## Reproduction

Use the pinned matching base build, an activated ESP-IDF v6.0.3 environment and a **new** isolated output location. The incremental link helper requires the original base build dependency graph and exact overlay file hashes; it does not rebuild an arbitrary independently modified source tree. Run the source checks and the overlay verifier from the project root:

```sh
(cd dotdock && sha256sum -c ../docs/validation-v23/native-source-SHA256SUMS)
python dotdock/current-renderer/verify-target-link.py \
  --build /path/to/pinned/base-build \
  --overlay dotdock/current-renderer \
  --calc dotdock/current-renderer/dotdock_calc.cpp \
  --output /path/to/new/bench-output
python -m esptool --chip esp32s3 elf2image \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  --elf-sha256-offset 0xb0 --flash-mmu-page-size 64KB \
  --min-rev-full 0 --max-rev-full 99 \
  -o /path/to/new/bench-output/wisp.bin /path/to/new/bench-output/wisp.elf
python dotdock/hardware-qa/verify_v23_evidence.py --app /path/to/new/bench-output/wisp.bin
```

Then, from the same exact verified base-build directory, create a merged image **offline only**:

```sh
python -m esptool --chip esp32s3 merge-bin --flash-mode dio --flash-freq 80m \
  --flash-size 16MB --pad-to-size 16MB \
  -o /path/to/new/bench-output/dotdock-v23-bench-only-merged.bin \
  0x0 bootloader/bootloader.bin 0x8000 partition_table/partition-table.bin \
  0xf000 ota_data_initial.bin 0x20000 /path/to/new/bench-output/wisp.bin \
  0x920000 glyphs.bin 0xd30000 fonts.bin
```

Verify the merged artifact in the project root with:

```sh
python dotdock/hardware-qa/verify_bench_image.py /path/to/new/bench-output/dotdock-v23-bench-only-merged.bin
```

The existing [exact receipt](validation-v23/bench-image-receipt.json) pins each region and the final image hash. The expected app is 4,133,104 bytes (12.408% slot free); the whole padded image is 16,777,216 bytes. A different build may have different hashes, even when derived from the same source. Do not change the expected receipt just to make this check pass; collect independent evidence for any new build. The verifier is read-only and intentionally reports physical release readiness false.

## Device gates

- Record physical board/chip revision and actual flash/PSRAM. Check screen, mic/speaker and USB before installing.
- Make a private stock firmware backup and verify its checksum; use a device-matching complete fallback to recover. This padded image would overwrite the full flash, including existing settings. Do not override device security, and do not use the image on a different board.
- Test offline and unpaired first. Capture the actual screen, touch, sound and runtime performance using the [hardware acceptance guide](DOTDOCK-TESTING.md). Wi-Fi, owner pairing, device authorization, revocation, real microphone/speaker and actual live Dot transport are still open.
- Plain Wisp is a separate fallback and must be independently configured with the intended owner's supported provider credentials; the bench image is not that fallback.
