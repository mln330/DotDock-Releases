cmake_minimum_required(VERSION 3.22)
project(dotdock_browser_renderer C CXX)
set(CMAKE_CXX_STANDARD 20)
set(SRC "" CACHE PATH "Wisp native source root")
set(LVGL "${SRC}/firmware/managed_components/lvgl__lvgl" CACHE PATH "Pinned LVGL 9.5 source")
set(LV_BUILD_CONF_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE PATH "")
set(CONFIG_LV_BUILD_DEMOS OFF CACHE BOOL "")
set(CONFIG_LV_BUILD_EXAMPLES OFF CACHE BOOL "")
set(CONFIG_LV_USE_THORVG_INTERNAL OFF CACHE BOOL "")
add_subdirectory("${LVGL}" lvgl)
add_executable(dotdock-renderer browser-emulator-lvgl.cpp
 "${SRC}/components/wisp_shell/src/dotdock_home.cpp"
 "${SRC}/components/wisp_shell/src/dotdock_scene.cpp"
 "${SRC}/components/wisp_shell/src/dotdock.cpp"
 "${SRC}/components/wisp_hal/src/display_geometry.cpp"
 "${SRC}/components/wisp_base/src/error.cpp"
 "${SRC}/components/wisp_base/src/value.cpp"
 "${SRC}/components/wisp_base/src/json.cpp"
 "${SRC}/components/wisp_ui/src/theme.cpp")
foreach(component wisp_base wisp_shell wisp_hal wisp_os wisp_ui)
 target_include_directories(dotdock-renderer PRIVATE "${SRC}/components/${component}/include")
endforeach()
target_include_directories(dotdock-renderer PRIVATE "${SRC}/components/wisp_ui/src" "${SRC}/firmware/managed_components/bblanchon__arduinojson/src")
target_compile_definitions(dotdock-renderer PRIVATE DOTDOCK_SYNTHETIC_DEMO=1 NDEBUG)
target_link_libraries(dotdock-renderer PRIVATE lvgl)
set_target_properties(dotdock-renderer PROPERTIES SUFFIX ".mjs")
target_link_options(dotdock-renderer PRIVATE -sMODULARIZE=1 -sEXPORT_ES6=1 -sENVIRONMENT=web,node -sEXPORTED_RUNTIME_METHODS=ccall -sALLOW_MEMORY_GROWTH=1)
