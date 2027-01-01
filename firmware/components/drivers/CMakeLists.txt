# Thin layer over the chip. What can be decided without it belongs to core.
idf_component_register(SRC_DIRS "src"
                       INCLUDE_DIRS "include"
                       EMBED_TXTFILES "src/page.html"
                       REQUIRES app_update board core esp_adc esp_driver_twai esp_event esp_http_server esp_netif mqtt tcp_transport
                       PRIV_REQUIRES bootloader_support esp_app_format esp_driver_gpio esp_driver_uart esp_eth esp-tls esp_http_client esp_hw_support esp_rom esp_timer esp_wifi lwip mbedtls nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
