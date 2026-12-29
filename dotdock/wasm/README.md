# Rebuild the actual native renderer

Emscripten 7.0.5, CMake/Ninja, pinned LVGL 9.5.0, native source root. No duplicate Site deployment is performed here.

```sh
emcmake cmake -S dotdock/wasm -B build/wasm-ui-v2 -G Ninja -DSRC="$PWD"
cmake --build build/wasm-ui-v2 -j2
node dotdock/wasm/test-renderer.mjs "$PWD/build/wasm-ui-v2/dotdock-renderer.mjs" captures-wasm
python dotdock/wasm/rgba_to_png.py captures-wasm
```

The CMake target defaults to the pinned firmware managed LVGL; override `-DLVGL=/path/to/pinned/lvgl` when using a simulator-only checkout. `lv_conf.h` adapts native Wisp memory/logging to a browser host and enables the same 16/24/32/48 bitmap fonts. `DotDockHome`, `Session` and `SceneView` are compiled from the actual component sources. Browser provides display, time and touch, not ESP32 peripherals. No live relay, microphone, identity authority or credential handling.

Existing Site update: replace only `dotdock-renderer.mjs` and `dotdock-renderer.wasm` from this build in the existing private test Site, preserving its canvas loader (`createRenderer({canvas})`) and licenses. The same module also runs in Node for acceptance. No API keys or account data go in that Site.

Exports: dd_render_init(), dd_render_tick(ms), dd_render_touch(x,y,pressed), dd_render_view(JSON) and dd_render_identity(name). A rejected view returns 0 and renders an unavailable view. View presentation is synthetic-only at the shell entry point; actual production owner/reveal authorization is not implemented. Module filenames remain stable for the parent-owned deployment. The test harness emits RGBA frames and assertions; convert frames to PNG without resizing for visual comparison.

A third test-harness argument may point to example-config.json; presentation.display_name is applied at runtime, without code changes. Other config fields are a documented scaffold, not implemented commissioning.

Include `dotdock/wasm/licenses/` and the original Wisp/LVGL/ArduinoJson notices with distributed renderer artifacts. The delivery bundle includes both sets.
