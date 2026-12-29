#!/bin/bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd); src="${DOTDOCK_SOURCE_ROOT:-$(cd "$here/../.." && pwd)}"; root="${DOTDOCK_BUILD_WORKSPACE:-$(dirname "$src")}"; old="${DOTDOCK_OLD_WASM_BUILD:-$src/build/wasm-ui-v2}"; sdk="${DOTDOCK_EMSDK:-$root/dotdock-emsdk-slim}"; v8="${DOTDOCK_V8_SOURCE:-$root/dotdock-generic-dashboard-qa/native-candidate}"; export EM_CONFIG="$sdk/config.py"; export PATH="$sdk/bin:$sdk/emscripten:$PATH"; em="$sdk/emscripten/em++"
common=(-DDOTDOCK_SYNTHETIC_DEMO=1 -DLV_CONF_INCLUDE_SIMPLE -DLV_KCONFIG_IGNORE -DLV_LVGL_H_INCLUDE_SIMPLE -DNDEBUG -std=gnu++20 -I"$here/include" -I"$src/components/wisp_base/include" -I"$src/components/wisp_shell/include" -I"$src/components/wisp_hal/include" -I"$src/components/wisp_os/include" -I"$src/components/wisp_ui/include" -I"$src/components/wisp_ui/src" -I"$src/firmware/managed_components/bblanchon__arduinojson/src" -isystem "$src/firmware/managed_components/lvgl__lvgl" -isystem "$src/dotdock/wasm" -isystem "$old/lvgl")
if [[ "${1:-}" == unpaired ]];then common=("${common[@]:1}");out="$here/unpaired";else out="$here/dist";fi
mkdir -p "$out"
"$em" "${common[@]}" -c "$here/dotdock_home.cpp" -o "$out/dotdock_home.o" & a=$!
"$em" "${common[@]}" -c "$here/browser-emulator-lvgl.cpp" -o "$out/renderer.o" & b=$!
"$em" "${common[@]}" -c "$here/dotdock_scene.cpp" -o "$out/dotdock_scene.o" & c=$!
wait "$a";wait "$b";wait "$c"
obj="$old/CMakeFiles/dotdock-renderer.dir"; objs="$obj$src/components"
"$em" -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sEXPORTED_RUNTIME_METHODS=ccall -sALLOW_MEMORY_GROWTH=1 "$out/renderer.o" "$out/dotdock_home.o" "$out/dotdock_scene.o" "$v8/dotdock_calc.o" "$objs/wisp_shell/src/dotdock.cpp.o" "$objs/wisp_hal/src/display_geometry.cpp.o" "$objs/wisp_base/src/error.cpp.o" "$objs/wisp_base/src/value.cpp.o" "$objs/wisp_base/src/json.cpp.o" "$objs/wisp_ui/src/theme.cpp.o" "$old/lvgl/lib/liblvgl.a" -o "$out/dotdock-renderer.mjs"
