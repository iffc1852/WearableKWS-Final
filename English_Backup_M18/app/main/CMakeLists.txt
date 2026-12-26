idf_component_register(SRCS "main.c" "fixed_g2p.c" INCLUDE_DIRS "."
 REQUIRES m16 cn_stream espressif__esp-sr espressif__esp-dl espressif__dl_fft espressif__cjson esp_driver_i2s esp_timer esp_psram heap esp_system esp_partition spi_flash)

target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage)

# No vendor library is patched; loader text add resolves through bounded registry.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_mn_commands_add")
