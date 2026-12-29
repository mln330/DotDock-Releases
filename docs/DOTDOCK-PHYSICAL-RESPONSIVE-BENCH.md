# Full physical-board responsive renderer bench

The complete physical LCDWiki ES3C35P (ESP32-S3 N16R8) source build has been
reproduced with the current native DotDock renderer, including adaptive rows.
This is **an offline, unpaired bench candidate**, not enabled voice/Dot
integration. The old exact v23 image and plain Wisp fallback remain separate.
Do not load this image onto a different board or overwrite stock before
identification, backup and explicit authorization.

## Reproduce a clean physical build

The opt-in option `DOTDOCK_CURRENT_RENDERER=ON` uses the current Home,
SceneView and calculator sources in the physical Wisp shell. All dependent
objects are rebuilt with the same public overlay header ABI; no manual
library substitution. Activate ESP-IDF v6.0.3 and use an isolated build and
sdkconfig. From a fresh checkout in `firmware/`:

```sh
idf.py -B build-physical -D IDF_TARGET=esp32s3 \
 -D SDKCONFIG=build-physical/sdkconfig-bootstrap -D WISP_BOARD=lcdwiki_es3c35p reconfigure
idf.py -B build-physical bmgr -c ../boards -b lcdwiki_es3c35p
idf.py -B build-physical -D IDF_TARGET=esp32s3 \
 -D SDKCONFIG=build-physical/sdkconfig \
 -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;components/gen_bmgr_codes/board_manager.defaults' \
 -D WISP_BOARD=lcdwiki_es3c35p -D DOTDOCK_CURRENT_RENDERER=ON reconfigure
cmake --build build-physical --parallel 6
python ../dotdock/hardware-qa/verify_physical_renderer_graph.py build-physical/compile_commands.json
```

Use the original locked component versions; the bootstrap phase may temporarily
omit the board-specific ST77922 dependency until the board manager generates
its manifest. The final build reproduced the original 16-dependency lock
without a change. Required font/glyph asset source is included in the repo.

For a fresh artifact offline, inspect the app and bootloader with
`python -m esptool --chip esp32s3 image-info`, decode the partition table, then
merge from the build directory using the **exact** `flash_args` file:

```sh
python -m esptool --chip esp32s3 merge-bin --pad-to-size 16MB -o new-bench.bin @flash_args
```

Generate a fresh independent manifest from the actual six build components;
verify the merged bytes and erased gaps with `verify_bench_image.py --manifest`.
Do not substitute an old receipt or assert byte-identical binaries when the
source/build path or descriptor version changes.

## Verified Dec 23 evening

The full ESP-IDF link and all 2,034 build steps completed. The app is 4,133,664
bytes, 560 bytes larger than the earlier v23 exact image, and has 584,928 bytes
(12.396%) left in its 4,718,592-byte OTA slot. Static internal DRAM data 20,916
and BSS 25,000 bytes match the prior release; runtime heap/CPU/power are still
unmeasured. Flash headers, image checksums and validation hashes passed.
The compile graph verified all three overlay sources exactly once, and both
ABI dependents included the overlay before base headers. Five intentional
compile-graph failure cases were tested. The 16 MiB merged image verified all
six source ranges and all unused bytes erased. See
[exact build receipt](validation-physical-responsive/bench-image-receipt.json).

No physical board was connected, flashed, booted or paired. No actual
microphone/speaker, Wi-Fi, touch or permanent Dot transport is established.
The regular browser emulator's previously deployed WASM is unchanged.
[Physical acceptance gates](DOTDOCK-TESTING.md) remain mandatory; use the
plain Wisp fallback if the new board arrives too late for the hardware test.
