# Thin layer over the chip. What can be decided without it belongs to core.
idf_component_register(SRC_DIRS "src"
                       INCLUDE_DIRS "include"
                       REQUIRES board core esp_adc esp_driver_twai esp_event mqtt tcp_transport
                       PRIV_REQUIRES esp_driver_gpio esp_eth esp_hw_support esp_netif esp_rom esp_timer esp_wifi lwip nvs_flash)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
