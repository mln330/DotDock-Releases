#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); root=$(dirname "$here"); src="$root/dotdock-source"; old="$src/build/wasm-ui-v2"; sdk="$root/dotdock-emsdk-slim"; export EM_CONFIG="$sdk/config.py"; export PATH="$sdk/bin:$sdk/emscripten:$PATH"; em="$sdk/emscripten/em++"
common=(-DDOTDOCK_SYNTHETIC_DEMO=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_KCONFIG_IGNORE -DLV_LVGL_H_INCLUDE_SIMPLE -DNDEBUG -std=gnu++20 -I"$here/include" -I"$src/components/wisp_base/include" -I"$src/components/wisp_shell/include" -I"$src/components/wisp_hal/include" -I"$src/components/wisp_os/include" -I"$src/components/wisp_ui/include" -I"$src/components/wisp_ui/src" -I"$src/firmware/managed_components/bblanchon__arduinojson/src" -isystem "$src/firmware/managed_components/lvgl__lvgl" -isystem "$src/dotdock/wasm" -isystem "$old/lvgl")
"$em" "${common[@]}" -c "$here/dotdock_scene.cpp" -o "$here/dotdock_scene.o" & a=$!
"$em" "${common[@]}" -c "$here/dotdock_calc.cpp" -o "$here/dotdock_calc.o" & b=$!
"$em" "${common[@]}" -c "$src/components/wisp_shell/src/dotdock_home.cpp" -o "$here/dotdock_home.o" & c=$!
"$em" "${common[@]}" -c "$src/dotdock/wasm/browser-emulator-lvgl.cpp" -o "$here/renderer.o" & d=$!
wait "$a";wait "$b";wait "$c";wait "$d"
obj="$old/CMakeFiles/dotdock-renderer.dir"; objs="$obj$src/components";mkdir -p "$here/dist"
"$em" -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sEXPORTED_RUNTIME_METHODS=ccall -sALLOW_MEMORY_GROWTH=1 "$here/renderer.o" "$here/dotdock_home.o" "$here/dotdock_scene.o" "$here/dotdock_calc.o" "$objs/wisp_shell/src/dotdock.cpp.o" "$objs/wisp_hal/src/display_geometry.cpp.o" "$objs/wisp_base/src/error.cpp.o" "$objs/wisp_base/src/value.cpp.o" "$objs/wisp_base/src/json.cpp.o" "$objs/wisp_ui/src/theme.cpp.o" "$old/lvgl/lib/liblvgl.a" -o "$here/dist/dotdock-renderer.mjs"
