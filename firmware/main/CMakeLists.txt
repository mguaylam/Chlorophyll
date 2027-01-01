idf_component_register(SRCS "app_main.cpp"
                       PRIV_REQUIRES board core drivers espcoredump esp_psram esp_system esp_timer)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wall -Wextra -Werror)
