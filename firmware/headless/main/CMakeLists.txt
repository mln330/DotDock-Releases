set(ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
set(UI "${ROOT}/dotdock/current-renderer")
set(C "${ROOT}/components")
set(_mailbox_src)
set(_event_sender "${ROOT}/dotdock/event-gateway/esp32-sender")
if(DOTDOCK_HEADLESS_MAILBOX_QA)
  set(_mailbox_src "${ROOT}/dotdock/device-mailbox/durable/native-runtime.cpp" "${ROOT}/dotdock/device-mailbox/native-psa.cpp" "${ROOT}/dotdock/device-mailbox/native-client.cpp" "${ROOT}/dotdock/device-mailbox/native-pairing.cpp" "${ROOT}/dotdock/device-mailbox/native-pairing-client.cpp" "${ROOT}/dotdock/device-mailbox/native-event-job.cpp" "${ROOT}/dotdock/device-mailbox/native-event-transport.cpp" "${ROOT}/dotdock/device-mailbox/native-event-site.cpp" "${_event_sender}/pinned_peer.c" "${_event_sender}/http_bounds.c" "${_event_sender}/signed_exchange.c" "${_event_sender}/esp_pinned_tls.c" "${_event_sender}/esp_signed_exchange.c" "${_event_sender}/dns_packet.c" "${_event_sender}/esp_dns_resolve.c")
endif()
idf_component_register(SRCS "main.cpp" ${_mailbox_src} "${UI}/dotdock_home.cpp" "${UI}/dotdock_scene.cpp" "${UI}/dotdock_calc.cpp"
  "${C}/wisp_shell/src/dotdock.cpp" "${C}/wisp_hal/src/display_geometry.cpp"
  "${C}/wisp_base/src/error.cpp" "${C}/wisp_base/src/value.cpp" "${C}/wisp_base/src/json.cpp"
  "${C}/wisp_ui/src/theme.cpp"
  INCLUDE_DIRS "${UI}/include" "${C}/wisp_base/include" "${C}/wisp_shell/include"
  "${C}/wisp_hal/include" "${C}/wisp_os/include" "${C}/wisp_ui/include" "${C}/wisp_ui/src"
  EMBED_FILES "screen.html"
  REQUIRES efuse esp_security esp_wifi esp_netif esp_event esp_http_server nvs_flash esp_timer esp_hw_support bootloader_support esp_driver_uart lwip mbedtls esp_http_client esp-tls)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-missing-field-initializers)

target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_HEADLESS_VIEW_BENCH=1)

if(DOTDOCK_HEADLESS_USB_BRIDGE)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_HEADLESS_USB_BRIDGE=1)
endif()

if(DOTDOCK_HEADLESS_LAN_BENCH)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_HEADLESS_LAN_BENCH=1)
endif()

if(DOTDOCK_HEADLESS_MAILBOX_QA)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_HEADLESS_MAILBOX_QA=1)
    target_include_directories(${COMPONENT_LIB} PRIVATE "${ROOT}/dotdock/device-mailbox" "${_event_sender}")
endif()

if(DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE DOTDOCK_HEADLESS_DURABLE_PUBLIC_TEST=1 DOTDOCK_HEADLESS_RELAY_ORIGIN="${DOTDOCK_HEADLESS_RELAY_ORIGIN}")
endif()
