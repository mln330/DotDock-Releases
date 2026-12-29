# ESP-IDF firmware project. Builds firmware/main (which pulls in
# wisp_app + wisp_port_esp, and -- via WISP_BOARD -- exactly one
# boards/<name>/board.cpp) against every portable wisp_* component plus
# the ESP-only wisp_port_esp port.
#
# Activate the pinned ESP-IDF v6.0.3 environment first (export.sh is a
# bash script; the user's shell is fish). Order: set-target -> bmgr ->
# build (see AGENTS.md section 4):
#   bash -c '. ~/esp/esp-idf-v6.0.3/export.sh && cd firmware && idf.py set-target esp32s3 && idf.py bmgr -c ../boards -b waveshare_esp32_s3_touch_amoled_2_16 && idf.py build'
# set-target selects the esp32s3 target and (via the component manager)
# fetches esp_board_manager, whose idf.py extension provides `idf.py bmgr`
# -- on a fresh checkout bmgr isn't available before that. bmgr then
# generates the gitignored components/gen_bmgr_codes/ from
# boards/<name>/board_*.yaml + setup_device.c; rerun it whenever the
# board YAML changes.

cmake_minimum_required(VERSION 3.16)

# Same firmware project, optional screenless test profile: no physical panel,
# codec or PSRAM dependency. Shared current DotDock home/scene/transport code.
option(DOTDOCK_HEADLESS "Build the DotDock virtual display board profile" OFF)
option(DOTDOCK_HEADLESS_USB_BRIDGE "Enable USB-only ViewSpec injection on isolated AP viewer bench" OFF)
option(DOTDOCK_HEADLESS_LAN_BENCH "Opt-in public-only home Wi-Fi bench with local AP provisioning" OFF)
if(DOTDOCK_HEADLESS_LAN_BENCH AND NOT DOTDOCK_HEADLESS_USB_BRIDGE)
    message(FATAL_ERROR "LAN bench requires the public-only headless USB bridge")
endif()
option(DOTDOCK_HEADLESS_MAILBOX_QA "Compile native encrypted mailbox QA receiver on LAN bench" OFF)
if(DOTDOCK_HEADLESS_MAILBOX_QA AND NOT DOTDOCK_HEADLESS_LAN_BENCH)
    message(FATAL_ERROR "Mailbox QA needs public-only LAN headless bench")
endif()
option(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST "Real persistent public-information voice link; not private dashboard" OFF)
set(DOTDOCK_HEADLESS_RELAY_ORIGIN "" CACHE STRING "Optional exact HTTPS public bench relay origin, never set for release builds")
if(NOT DOTDOCK_HEADLESS_RELAY_ORIGIN STREQUAL "" AND NOT DOTDOCK_HEADLESS_RELAY_ORIGIN MATCHES "^https://[a-z0-9-]+(\\.[a-z0-9-]+)*\\.chatgpt\\.site$")
 message(FATAL_ERROR "Headless relay requires an exact HTTPS chatgpt.site origin")
endif()

if(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST AND NOT DOTDOCK_HEADLESS_MAILBOX_QA)
 message(FATAL_ERROR "Durable public test requires headless mailbox QA build")
endif()
option(DOTDOCK_CURRENT_RENDERER "Use the current native DotDock renderer on a physical Wisp board" OFF)
option(DOTDOCK_PHYSICAL_USB_BENCH "Offline USB-Serial-JTAG view verification on ES3C35P" OFF)
option(DOTDOCK_APPLIANCE_WIFI "Physical touchscreen Wi-Fi setup with no inbound service" OFF)
option(DOTDOCK_APPLIANCE_PAIRING_QA "Opt-in native touchscreen synthetic pairing commissioning" OFF)
option(DOTDOCK_VOICE_PREWAKE "Device-authorized early voice intent; requires compatible secure gateway" OFF)
option(DOTDOCK_APPLIANCE_DURABLE "Native physical panel durable owner link; requires pre-existing protected boot/storage" OFF)
option(DOTDOCK_OWNER_GATEWAY_SELECTION "Physical owner-confirmed Site selection, sealed origin; no generic embedded owner URL" OFF)
set(DOTDOCK_DURABLE_ORIGIN "" CACHE STRING "Owner's exact HTTPS DotDock Site (optional bootstrap migration only with selector)")
# Independent product release numbering; do not alter upstream Wisp tags.
# A signed public manifest and image use the exact ESP app-desc string.
set(DOTDOCK_RELEASE_SEQUENCE "" CACHE STRING "Monotonic DotDock release sequence (1..999999999)")
set(DOTDOCK_RELEASE_VERSION "" CACHE STRING "DotDock release version MAJOR.MINOR.PATCH")
set(DOTDOCK_OTA_REPO "" CACHE STRING "Explicit tokenless GitHub public release repo owner/name")
set(DOTDOCK_OTA_FALLBACK_REPO "" CACHE STRING "Optional exact second GitHub public release repo owner/name")
set(DOTDOCK_OTA_PUBLIC_KEY "" CACHE FILEPATH "Owner-approved RSA-3072 manifest PUBLIC KEY PEM only")
if(NOT DOTDOCK_RELEASE_SEQUENCE STREQUAL "" OR NOT DOTDOCK_RELEASE_VERSION STREQUAL "")
 if(NOT DOTDOCK_APPLIANCE_DURABLE OR NOT DOTDOCK_RELEASE_SEQUENCE MATCHES "^[1-9][0-9]*$" OR DOTDOCK_RELEASE_SEQUENCE GREATER 999999999 OR NOT DOTDOCK_RELEASE_VERSION MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
  message(FATAL_ERROR "DotDock release version requires protected appliance, positive numeric sequence and numeric SemVer")
 endif()
 string(REPLACE "." ";" _dd_components "${DOTDOCK_RELEASE_VERSION}")
 foreach(_dd_part IN LISTS _dd_components)
  string(LENGTH "${_dd_part}" _dd_digits)
  if(_dd_digits GREATER 5)
   message(FATAL_ERROR "DotDock release version component exceeds 5 digits")
  endif()
 endforeach()
 set(_dd_release_version "dd${DOTDOCK_RELEASE_SEQUENCE}-${DOTDOCK_RELEASE_VERSION}")
 string(LENGTH "${_dd_release_version}" _dd_release_len)
 if(_dd_release_len GREATER 31)
  message(FATAL_ERROR "DotDock release version exceeds ESP app-desc field")
 endif()
endif()
if(NOT DOTDOCK_OTA_REPO STREQUAL "" OR NOT DOTDOCK_OTA_PUBLIC_KEY STREQUAL "" OR NOT DOTDOCK_OTA_FALLBACK_REPO STREQUAL "")
 if(NOT DOTDOCK_APPLIANCE_DURABLE OR NOT DOTDOCK_OTA_REPO MATCHES "^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$" OR NOT DEFINED _dd_release_version OR NOT EXISTS "${DOTDOCK_OTA_PUBLIC_KEY}")
  message(FATAL_ERROR "OTA requires explicit release-only repo, release numbering, and manifest public key PEM")
 endif()
 if(NOT DOTDOCK_OTA_FALLBACK_REPO STREQUAL "")
  string(TOLOWER "${DOTDOCK_OTA_REPO}" _dd_primary_lower)
  string(TOLOWER "${DOTDOCK_OTA_FALLBACK_REPO}" _dd_fallback_lower)
  if(NOT DOTDOCK_OTA_FALLBACK_REPO MATCHES "^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$" OR _dd_primary_lower STREQUAL _dd_fallback_lower)
   message(FATAL_ERROR "OTA fallback requires a distinct, exact public repo")
  endif()
 endif()
 # Refuse private-key or mixed key input even before embedding.
 file(SIZE "${DOTDOCK_OTA_PUBLIC_KEY}" _dd_pub_size)
 file(READ "${DOTDOCK_OTA_PUBLIC_KEY}" _dd_pub)
 if(_dd_pub_size GREATER 1024 OR NOT _dd_pub MATCHES "^-----BEGIN PUBLIC KEY-----[\r\n]+[A-Za-z0-9+/=\r\n]+-----END PUBLIC KEY-----[\r\n]*$")
  message(FATAL_ERROR "Only one bounded PUBLIC KEY PEM is accepted; no private key may be embedded")
 endif()
endif()

set(DOTDOCK_DURABLE_ROOT_SLOT "" CACHE STRING "Explicitly separately commissioned dedicated HMAC root slot, 0-5")
set(DOTDOCK_PROTECTED_WORK_ORIGIN "" CACHE STRING "Exact independently approved protected work gateway; empty disables private data")
option(DOTDOCK_PROTECTED_DASHBOARD "Optional independently authorized private dashboard on the exact protected LCD" OFF)
if(DOTDOCK_PROTECTED_DASHBOARD AND (NOT DOTDOCK_APPLIANCE_DURABLE OR (DOTDOCK_PROTECTED_WORK_ORIGIN STREQUAL "" AND NOT DOTDOCK_OWNER_GATEWAY_SELECTION)))
 message(FATAL_ERROR "Private dashboard requires explicit protected physical work gateway and durable appliance")
endif()
if(NOT DOTDOCK_PROTECTED_WORK_ORIGIN STREQUAL "")
 if(NOT DOTDOCK_APPLIANCE_DURABLE OR NOT DOTDOCK_PROTECTED_WORK_ORIGIN STREQUAL DOTDOCK_DURABLE_ORIGIN OR DOTDOCK_PROTECTED_WORK_ORIGIN MATCHES "dotdock-device-link-commissioning|dotdock-display-test-lab")
  message(FATAL_ERROR "Private work requires the exact separately verified protected physical gateway, never public commissioning or test lab")
 endif()
endif()

if(DOTDOCK_VOICE_PREWAKE AND NOT DOTDOCK_APPLIANCE_DURABLE)
 message(FATAL_ERROR "DOTDOCK_VOICE_PREWAKE requires protected physical native voice")
endif()
if(DOTDOCK_OWNER_GATEWAY_SELECTION AND NOT DOTDOCK_APPLIANCE_DURABLE)
 message(FATAL_ERROR "Selected owner Site is enabled only for the protected physical appliance")
endif()
set(_dd_origin_ready OFF)
if(DOTDOCK_DURABLE_ORIGIN MATCHES "^https://[a-z0-9-]+(\\.[a-z0-9-]+)*\\.chatgpt\\.site$" OR (DOTDOCK_OWNER_GATEWAY_SELECTION AND DOTDOCK_DURABLE_ORIGIN STREQUAL ""))
 set(_dd_origin_ready ON)
endif()
if(DOTDOCK_APPLIANCE_DURABLE AND (NOT DOTDOCK_APPLIANCE_WIFI OR DOTDOCK_HEADLESS OR DOTDOCK_PHYSICAL_USB_BENCH OR DOTDOCK_APPLIANCE_PAIRING_QA OR NOT _dd_origin_ready OR NOT DOTDOCK_DURABLE_ROOT_SLOT MATCHES "^[0-5]$"))
 message(FATAL_ERROR "Durable appliance requires physical appliance Wi-Fi, no USB/legacy QA, exact Site origin, and explicit pre-existing root slot")
endif()

set(DOTDOCK_PAIRING_QA_ORIGIN "" CACHE STRING "Exact HTTPS commissioning Site origin (synthetic only)")
if(DOTDOCK_APPLIANCE_PAIRING_QA AND (NOT DOTDOCK_APPLIANCE_WIFI OR DOTDOCK_HEADLESS OR DOTDOCK_PHYSICAL_USB_BENCH OR NOT DOTDOCK_PAIRING_QA_ORIGIN MATCHES "^https://[a-z0-9-]+(\\.[a-z0-9-]+)*\\.chatgpt\\.site$"))
    message(FATAL_ERROR "Synthetic pairing QA requires appliance Wi-Fi and an exact HTTPS chatgpt.site origin")
endif()
if(DOTDOCK_APPLIANCE_WIFI AND (DOTDOCK_HEADLESS OR DOTDOCK_PHYSICAL_USB_BENCH OR NOT DOTDOCK_CURRENT_RENDERER))
    message(FATAL_ERROR "Appliance Wi-Fi requires physical current renderer, not USB bench")
endif()
if(DOTDOCK_PHYSICAL_USB_BENCH AND (DOTDOCK_HEADLESS OR NOT DOTDOCK_CURRENT_RENDERER))
    message(FATAL_ERROR "Physical USB bench requires physical current renderer")
endif()
if(DOTDOCK_HEADLESS_USB_BRIDGE AND NOT DOTDOCK_HEADLESS)
    message(FATAL_ERROR "USB bench requires DOTDOCK_HEADLESS")
endif()
if(DOTDOCK_HEADLESS)
    set(COMPONENT_DIRS "$ENV{IDF_PATH}/components" "${CMAKE_CURRENT_LIST_DIR}/headless/main")
    set(COMPONENTS main)
    include($ENV{IDF_PATH}/tools/cmake/project.cmake)
    idf_build_set_property(DEPENDENCIES_LOCK "${CMAKE_CURRENT_LIST_DIR}/headless/dependencies.lock.${IDF_TARGET}")
    idf_build_set_property(COMPILE_DEFINITIONS
        "LV_CONF_PATH=\"${CMAKE_CURRENT_LIST_DIR}/../dotdock/wasm/lv_conf.h\"" APPEND)
    # Match the normal physical ESP32-S3 panel's verified SIMD fill/copy path.
    if(IDF_TARGET STREQUAL "esp32s3")
      idf_build_set_property(COMPILE_DEFINITIONS "WISP_LV_DRAW_SW_ASM_INCLUDE=\"${CMAKE_CURRENT_LIST_DIR}/../components/wisp_port_esp/lv_blend/esp32s3/lv_blend_esp32s3.h\"" APPEND)
    endif()
    project(dotdock_headless)
    if(IDF_TARGET STREQUAL "esp32s3")
      target_sources(__idf_main PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../components/wisp_port_esp/lv_blend/esp32s3/lv_color_blend_to_rgb565_esp32s3.S"
          "${CMAKE_CURRENT_LIST_DIR}/../components/wisp_port_esp/lv_blend/esp32s3/lv_rgb565_blend_normal_to_rgb565_esp32s3.S")
      target_link_libraries(__idf_main INTERFACE "-u lv_color_blend_to_rgb565_esp" "-u lv_rgb565_blend_normal_to_rgb565_esp")
    endif()
    return()
endif()


# Portable components (wisp_base/os/hal/core/net/voice/admin/ui/scene/agent/shell/app) plus
# the ESP-only wisp_port_esp port all live under components/; vendored
# upstream sources (third_party/lua, used only by wisp_scene) under
# third_party/; board-specific code (selected below via WISP_BOARD) lives
# under drivers/ (per-chip drivers); EXTRA_COMPONENT_DIRS tolerates a path
# that doesn't exist, so a board that needs no extra chip drivers still
# builds without one.
set(EXTRA_COMPONENT_DIRS
    ${CMAKE_CURRENT_LIST_DIR}/../components
    ${CMAKE_CURRENT_LIST_DIR}/../third_party
    ${CMAKE_CURRENT_LIST_DIR}/../drivers
)

# Selects which boards/<name>/board.cpp firmware/main/CMakeLists.txt
# compiles into this binary (see wisp::board::create_board(), declared in
# components/wisp_app/include/wisp/app/board.hpp). Override on the
# command line (idf.py -DWISP_BOARD=<name> build) to build for a
# different board.
set(WISP_BOARD waveshare_esp32_s3_touch_amoled_2_16 CACHE STRING "Board to build for (boards/<name>/board.cpp)")
if(DOTDOCK_APPLIANCE_DURABLE AND NOT WISP_BOARD STREQUAL "lcdwiki_es3c35p")
 message(FATAL_ERROR "Durable appliance candidate targets only lcdwiki_es3c35p")
endif()
if(DOTDOCK_APPLIANCE_PAIRING_QA AND NOT WISP_BOARD STREQUAL "lcdwiki_es3c35p")
    message(FATAL_ERROR "Synthetic pairing QA target is only validated for lcdwiki_es3c35p")
endif()
if(DOTDOCK_PHYSICAL_USB_BENCH AND NOT WISP_BOARD STREQUAL "lcdwiki_es3c35p")
    message(FATAL_ERROR "Physical USB bench is only validated for lcdwiki_es3c35p")
endif()

# The image's version (esp_app_desc_t::version, what the admin page and
# the firmware upload compare): X.Y.Z[-N-gHASH][-dirty] from git, see
# cmake/wisp_version.cmake. Must be set before project().
include(${CMAKE_CURRENT_LIST_DIR}/../cmake/wisp_version.cmake)
wisp_version(PROJECT_VER)
if(DEFINED _dd_release_version)
 set(PROJECT_VER "${_dd_release_version}")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# LVGL configuration (AGENTS.md's "LVGL configuration" pitfall): the lvgl/lvgl
# component's own CMake (env_support/cmake/esp.cmake) publicly defines
# LV_CONF_INCLUDE_SIMPLE, but lv_conf_internal.h checks LV_CONF_PATH
# *first* -- if it is defined (as it is here), that wins and LVGL
# #includes wisp's own components/wisp_ui/config/lv_conf.h instead of
# generating one from Kconfig. This must be set as a build-wide
# COMPILE_DEFINITIONS property (rather than e.g. a per-component
# target_compile_definitions call) between including project.cmake and
# calling project() below -- see that file's own header comment -- so it
# reaches every component's compile flags, including lvgl's own sources
# (idf_component_register() applies this property to each component it
# registers; see tools/cmake/component.cmake) and wisp_ui's
# ui_runtime.cpp, which both need to agree on the same lv_conf.h. The
# value must be the macro's literal replacement text, i.e. a
# double-quoted path (for `#include LV_CONF_PATH` to expand to
# `#include "<path>"`), not a bare path.
idf_build_set_property(
    COMPILE_DEFINITIONS
    "LV_CONF_PATH=\"${CMAKE_CURRENT_LIST_DIR}/../components/wisp_ui/config/lv_conf.h\""
    APPEND
)

# The ESP32-S3's SIMD fill and copy for LVGL's software renderer (see
# components/wisp_port_esp/lv_blend/esp32s3/lv_blend_esp32s3.h; the port
# component compiles the assembly for this target only). Build-wide for
# the same reason as LV_CONF_PATH: lv_conf.h reads it. Any other target
# leaves it undefined and builds LVGL's plain C path; a chip with its own
# draw unit or SIMD routines adds its own header here.
if(IDF_TARGET STREQUAL "esp32s3")
    idf_build_set_property(
        COMPILE_DEFINITIONS
        "WISP_LV_DRAW_SW_ASM_INCLUDE=\"${CMAKE_CURRENT_LIST_DIR}/../components/wisp_port_esp/lv_blend/esp32s3/lv_blend_esp32s3.h\""
        APPEND
    )
endif()

project(wisp)
# On-device acceptance timing: actual touch release to last LCD DMA completion.
# Never logs pixels, status content, or touch coordinates.
option(DOTDOCK_PHYSICAL_PERF_TEST "Log physical native navigation timing only" OFF)
if(DOTDOCK_PHYSICAL_PERF_TEST)
 if(NOT WISP_BOARD STREQUAL "lcdwiki_es3c35p" OR NOT DOTDOCK_CURRENT_RENDERER)
  message(FATAL_ERROR "Physical performance instrumentation requires the real ES3C35P panel")
 endif()
 target_compile_definitions(__idf_wisp_ui PRIVATE DOTDOCK_PHYSICAL_PERF_TEST=1)
 target_compile_definitions(__idf_wisp_shell PRIVATE DOTDOCK_PHYSICAL_PERF_TEST=1)
endif()


# esp_board_manager's generated component (components/gen_bmgr_codes/,
# regenerated by every `idf.py bmgr` run, so it cannot be edited) compiles
# the selected board directory via SRC_DIRS, i.e. every *.c/*.cpp in
# boards/<WISP_BOARD>/ -- which picks up Wisp's own board.cpp too. That
# file belongs to firmware/main (see main/CMakeLists.txt: it needs
# wisp_app/wisp_port_esp, which gen_bmgr_codes doesn't require, and
# compiling it twice would define create_board() twice), so drop it from
# gen_bmgr_codes' sources and leave it only setup_device.c (the bmgr
# factory entries).
if(TARGET __idf_gen_bmgr_codes)
    get_target_property(_wisp_bmgr_srcs __idf_gen_bmgr_codes SOURCES)
    list(FILTER _wisp_bmgr_srcs EXCLUDE REGEX "/boards/${WISP_BOARD}/board\\.cpp$")
    set_target_properties(__idf_gen_bmgr_codes PROPERTIES SOURCES "${_wisp_bmgr_srcs}")
endif()

# The rendering path is always built with -O2, whatever the global
# optimization level (connectivity spec 3.2: the release build is -Os,
# the debug build -Og). IDF adds the global level as a directory-wide
# compile option, so a target's own option, which comes later on the
# command line, wins. wisp_ui and wisp_port_esp's display/touch sources
# set it themselves; LVGL and the esp_lcd* components (the panel and touch
# drivers and the LCD flush path) are third-party, so it is set here.
idf_build_get_property(_wisp_components BUILD_COMPONENTS)
foreach(_wisp_component IN LISTS _wisp_components)
    if(_wisp_component MATCHES "^lvgl__lvgl$|(^|__)esp_lcd")
        idf_component_get_property(_wisp_lib ${_wisp_component} COMPONENT_LIB)
        get_target_property(_wisp_type ${_wisp_lib} TYPE)
        if(NOT _wisp_type STREQUAL "INTERFACE_LIBRARY")
            target_compile_options(${_wisp_lib} PRIVATE -O2)
            list(APPEND _wisp_o2_components ${_wisp_component})
        endif()
    endif()
endforeach()
message(STATUS "Rendering path built with -O2: ${_wisp_o2_components}")
