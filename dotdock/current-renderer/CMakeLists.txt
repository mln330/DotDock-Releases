cmake_minimum_required(VERSION 3.22)
project(dotdock_current_renderer C CXX)
set(CMAKE_CXX_STANDARD 20)
set(DOTDOCK_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "DotDock repository root")
set(RENDERER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "Current renderer overlay")
set(LVGL "${DOTDOCK_SOURCE}/firmware/managed_components/lvgl__lvgl" CACHE PATH "LVGL source from pinned IDF component lock")
set(ARDUINOJSON "${DOTDOCK_SOURCE}/firmware/managed_components/bblanchon__arduinojson/src" CACHE PATH "ArduinoJson include directory")
option(DOTDOCK_SYNTHETIC_DEMO "Compile an offline demonstration renderer" ON)
if(NOT EMSCRIPTEN)
  message(FATAL_ERROR "Use emcmake cmake (Emscripten SDK activated).")
endif()
if(NOT EXISTS "${LVGL}/CMakeLists.txt" OR NOT EXISTS "${ARDUINOJSON}/ArduinoJson.h")
  message(FATAL_ERROR "Populate pinned ESP-IDF managed components using dotdock/build_firmware.sh, or pass LVGL and ARDUINOJSON.")
endif()
set(LV_BUILD_CONF_DIR "${DOTDOCK_SOURCE}/dotdock/wasm" CACHE PATH "Pinned LVGL simulator configuration")
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "")
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "")
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "")
add_subdirectory("${LVGL}" lvgl)
set(component_root "${DOTDOCK_SOURCE}/components")
add_executable(dotdock-renderer
 "${RENDERER_SOURCE}/browser-emulator-lvgl.cpp"
 "${RENDERER_SOURCE}/dotdock_home.cpp"
 "${RENDERER_SOURCE}/dotdock_scene.cpp"
 "${RENDERER_SOURCE}/dotdock_calc.cpp"
 "${component_root}/wisp_shell/src/dotdock.cpp"
 "${component_root}/wisp_hal/src/display_geometry.cpp"
 "${component_root}/wisp_base/src/error.cpp"
 "${component_root}/wisp_base/src/value.cpp"
 "${component_root}/wisp_base/src/json.cpp"
 "${component_root}/wisp_ui/src/theme.cpp")
target_include_directories(dotdock-renderer PRIVATE "${RENDERER_SOURCE}/include")
foreach(component wisp_base wisp_shell wisp_hal wisp_os wisp_ui)
 target_include_directories(dotdock-renderer PRIVATE "${component_root}/${component}/include")
endforeach()
target_include_directories(dotdock-renderer PRIVATE "${component_root}/wisp_ui/src" "${ARDUINOJSON}")
target_compile_definitions(dotdock-renderer PRIVATE NDEBUG)
if(DOTDOCK_SYNTHETIC_DEMO)
 target_compile_definitions(dotdock-renderer PRIVATE DOTDOCK_SYNTHETIC_DEMO=1)
endif()
target_link_libraries(dotdock-renderer PRIVATE lvgl)
set_target_properties(dotdock-renderer PROPERTIES SUFFIX ".mjs")
target_link_options(dotdock-renderer PRIVATE -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sEXPORTED_RUNTIME_METHODS=ccall -sALLOW_MEMORY_GROWTH=1)
