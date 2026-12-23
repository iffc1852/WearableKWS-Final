idf_component_register(SRCS "m18_notice.c" "m17_rotation.c" "m17_rotation_nvs.c" "m17_auto_policy.c" "m17_demo_once.c" "bounded_store.c" "single_help_gate.c" "engine.c" "store_v1.c" "catalog.c" "clock.c" "transport.c" "wav.c" "export.c" "blob.c" "nvs_vfs.c" "platform.c" "provision_usb.c" "m17_softap.c" "m17_policy.c" "m17_test_seed.c"
 INCLUDE_DIRS "include" REQUIRES wk_prov espressif__cjson mbedtls nvs_flash esp_event esp_netif esp_wifi esp_http_client esp_timer esp_partition vfs esp_driver_gpio bootloader_support esp_app_format wifi_provisioning)
target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage -Wno-misleading-indentation -Wno-missing-field-initializers)
option(M19_DIAG_NO_TELEGRAM "M19 diagnostic build: prevent all Telegram HTTPS sends" ON)
if(M19_DIAG_NO_TELEGRAM)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_DIAG_NO_TELEGRAM=1)
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M19_DIAG_NO_TELEGRAM=0)
endif()
if(M17_RUNTIME_NO_SEED)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M17_RUNTIME_NO_SEED=1)
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M17_RUNTIME_NO_SEED=0)
 if(M17_SEED_HEADER_PATH)
  target_compile_definitions(${COMPONENT_LIB} PRIVATE M17_SEED_HEADER=\"${M17_SEED_HEADER_PATH}\")
 endif()
endif()

if(M16_LOCAL_ONLY)
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M16_LOCAL_ONLY=1)
else()
 target_compile_definitions(${COMPONENT_LIB} PRIVATE M16_LOCAL_ONLY=0)
endif()

# Payload validation refers back to transport syntax helpers; retain only these
# two tiny sections in the no-network profile, without a component cycle.
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,-u,ta_token_valid" "-Wl,-u,ta_chat_valid")
