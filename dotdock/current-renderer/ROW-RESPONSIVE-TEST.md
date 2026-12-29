# Responsive row native host regression

The renderer rows use measured 16px font widths inside their actual content
container. Short rows remain 29px tall; larger fields expand or wrap instead of
ellipsis/cropping. The fallback is generic (no special casing for weather or
specific values) and keeps the existing theme colors.

## Reproduce offline

From the repository root, after restoring the lock-selected managed components
under `firmware/managed_components/`:

```sh
bash dotdock/current-renderer/test-row-responsive.sh ./row-test-output
```

Requires Bash, GCC/G++ (C++20) or compatible Clang, binutils/ar, xargs, and a
host with the pinned LVGL 9.5.0 and ArduinoJson source. No Emscripten, device,
network call or firmware release is involved. The script compiles the actual
LVGL and renderer sources, not a mock geometry engine. It uses
`dotdock/wasm/lv_conf.h` (the renderer's pinned font/color configuration), actual
SceneView/CalcModel and existing UI theme. Default `JOBS=4` (1–8 allowed).
You may override `CC`, `CXX`, `AR`, `LVGL_SOURCE`, `ARDUINOJSON_INCLUDE` if
needed, using the exact pinned source/version. No dependencies are fetched.
The optional output path defaults to a new temporary directory; each run
creates a separate LVGL object directory.

The five fixture executions check full-width dark/light, direct narrow
width, and a real two-column grid in both themes. Assertions compare each
selected label's measured text height with the actual allocated LVGL label
height, verify label bounds fit its parent, verify normal row height remains
29px for compact fields, and require long and narrow rows to expand.
The fixture uses generic data: long planetary dimensions, a short date
and values, long equipment identifier and values. No live data is requested.
Output `*.ppm` files are actual 320×480 RGB565 framebuffer renders converted
to PPM RGB888 for easy visual inspection (not mock HTML). The `*.log` files
record each measured label and row geometry. Optional conversion to PNG
uses ordinary image tooling, for example `convert dark.ppm dark.png`.

This proves the shared native renderer's host geometry and visual regression.
It does not prove a new browser WASM build or physical hardware behavior; those
must be rebuilt/tested separately from the same source.

The actual one-shot public QA dashboard also exposed the original fixed-value
clipping in the full native shell. After the responsive-row change, a local
320 × 480 C++ LVGL host bench using the exact Home and Scene source renders
full values and scrolls to the remaining row in both themes:

- [Dark full shell](../../docs/validation-row-responsive/dark.png)
- [Light full shell](../../docs/validation-row-responsive/light.png)
- [Dark after scrolling](../../docs/validation-row-responsive/dark-scroll.png)

These are host-native headless bench captures with no live accounts and no
physical ESP32. They do not establish that the already deployed browser
WebAssembly has been rebuilt. That requires restoring the Emscripten toolchain.
