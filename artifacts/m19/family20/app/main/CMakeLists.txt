idf_component_register(SRCS "main.c" "fixed_g2p.c" INCLUDE_DIRS "."
 REQUIRES m16 cn_stream espressif__esp-sr espressif__esp-dl espressif__dl_fft espressif__cjson esp_app_format esp_driver_i2s esp_timer esp_psram heap esp_system esp_partition spi_flash)

target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage)
option(M19_VAD_SHADOW "Enable AFE WebRTC VAD observation without filtering notifications" OFF)
if(M19_VAD_SHADOW)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_VAD_SHADOW=1)
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_VAD_SHADOW=0)
endif()

# No vendor library is patched; loader text add resolves through bounded registry.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=esp_mn_commands_add")

option(M19_PCM_REPLAY "Finite PCM fixture through the same AFE and MN7, no PDM/network" OFF)
if(M19_PCM_REPLAY)
 if(DEFINED M19_DIAG_NO_TELEGRAM AND NOT M19_DIAG_NO_TELEGRAM)
  message(FATAL_ERROR "PCM replay requires M19_DIAG_NO_TELEGRAM=ON")
 endif()
 if(NOT EXISTS "${M19_REPLAY_HEADER}")
  message(FATAL_ERROR "Missing M19_REPLAY_HEADER")
 endif()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_PCM_REPLAY=1 M19_REPLAY_HEADER=\"${M19_REPLAY_HEADER}\")
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_PCM_REPLAY=0)
endif()

if(M19_DIAG_NO_TELEGRAM)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_DIAG_NO_TELEGRAM=1)
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_DIAG_NO_TELEGRAM=0)
endif()
