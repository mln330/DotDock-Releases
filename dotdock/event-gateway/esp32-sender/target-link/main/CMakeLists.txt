set(DD_SRC "$ENV{DOTDOCK_SENDER_DIR}")
if(NOT IS_DIRECTORY "${DD_SRC}")
  message(FATAL_ERROR "Set DOTDOCK_SENDER_DIR to the absolute esp32-sender directory")
endif()
idf_component_register(SRCS "main.c" "${DD_SRC}/pinned_peer.c" "${DD_SRC}/esp_pinned_tls.c" "${DD_SRC}/http_bounds.c" "${DD_SRC}/signed_exchange.c" "${DD_SRC}/esp_signed_exchange.c" "${DD_SRC}/dns_packet.c" "${DD_SRC}/esp_dns_resolve.c"
                       INCLUDE_DIRS "${DD_SRC}" REQUIRES esp-tls mbedtls lwip esp_timer esp_netif esp_hw_support)
