#!/usr/bin/env bash
# Compile the pinned project's LVGL C source and actual renderer C++ on a host.
# No network, no Emscripten, no firmware flashing. Requires GCC/G++ or Clang, ar.
# Usage: bash dotdock/current-renderer/test-row-responsive.sh [output-directory]
set -euo pipefail
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
base="${DOTDOCK_SOURCE:-$(cd "$here/../.." && pwd)}"
overlay="$base/dotdock/current-renderer"
scene="${SCENE_SOURCE:-$overlay/dotdock_scene.cpp}"
lvgl="${LVGL_SOURCE:-$base/firmware/managed_components/lvgl__lvgl}"
arduino="${ARDUINOJSON_INCLUDE:-$base/firmware/managed_components/bblanchon__arduinojson/src}"
conf="$base/dotdock/wasm"
components="$base/components"
out="${1:-$(mktemp -d)}"
mkdir -p "$out"
out=$(cd "$out" && pwd)
# Each run owns its object directory; no stale objects or existing workspace edits.
obj=$(mktemp -d "$out/lvgl-obj.XXXXXX")
cc="${CC:-gcc}"
cxx="${CXX:-g++}"
archive="${AR:-ar}"
jobs="${JOBS:-4}"
if ! [[ "$jobs" =~ ^[1-8]$ ]]; then echo "JOBS must be 1–8" >&2; exit 2; fi
for file in "$lvgl/lvgl.h" "$arduino/ArduinoJson.h" "$conf/lv_conf.h" "$scene" "$here/test-row-responsive.cpp"; do
 if [[ ! -f "$file" ]]; then
  echo "Missing pinned source: $file. Restore the lock-selected ESP-IDF managed components first." >&2
  exit 2
 fi
done
export lvgl conf obj cc
find "$lvgl/src" -name '*.c' -print0 | xargs -0 -P "$jobs" -I '{}' bash -c '
 source="$1"; name="${source#"$lvgl/src/"}"; name="${name//\//_}"
 "$cc" -w -O0 -DLV_CONF_INCLUDE_SIMPLE -DLV_KCONFIG_IGNORE -DLV_LVGL_H_INCLUDE_SIMPLE -I"$conf" -I"$lvgl" -c "$source" -o "$obj/$name.o"
' _ '{}' > "$out/lvgl-build.log" 2>&1 || { echo "LVGL build failed; see $out/lvgl-build.log" >&2; exit 1; }
"$archive" rcs "$obj/liblvgl.a" "$obj"/*.o
"$cxx" -std=c++20 -O0 -DLV_CONF_INCLUDE_SIMPLE -DLV_KCONFIG_IGNORE -DLV_LVGL_H_INCLUDE_SIMPLE \
 -I"$overlay" -I"$overlay/include" -I"$conf" -I"$lvgl" -I"$arduino" \
 -I"$components/wisp_base/include" -I"$components/wisp_shell/include" -I"$components/wisp_hal/include" \
 -I"$components/wisp_os/include" -I"$components/wisp_ui/include" -I"$components/wisp_ui/src" \
 "$here/test-row-responsive.cpp" "$scene" "$overlay/dotdock_calc.cpp" \
 "$components/wisp_base/src/error.cpp" "$components/wisp_base/src/value.cpp" \
 "$components/wisp_base/src/json.cpp" "$components/wisp_ui/src/theme.cpp" "$obj/liblvgl.a" -lm \
 -o "$out/test-row-responsive" > "$out/host-build.log" 2>&1 || { echo "Host renderer build failed; see $out/host-build.log" >&2; exit 1; }
"$out/test-row-responsive" 288 0 "$out/dark.ppm" > "$out/dark.log" 2>&1
"$out/test-row-responsive" 288 1 "$out/light.ppm" > "$out/light.log" 2>&1
"$out/test-row-responsive" 136 0 "$out/narrow.ppm" > "$out/narrow.log" 2>&1
"$out/test-row-responsive" 288 0 "$out/grid.ppm" grid > "$out/grid.log" 2>&1
"$out/test-row-responsive" 288 1 "$out/grid-light.ppm" grid > "$out/grid-light.log" 2>&1
for tag in dark light narrow grid grid-light; do tail -1 "$out/$tag.log"; done
echo "Native LVGL framebuffer fixtures and geometry logs: $out"
