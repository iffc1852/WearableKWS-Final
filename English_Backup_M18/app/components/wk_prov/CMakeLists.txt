idf_component_register(SRCS "session.c" "payload.c" "window.c" INCLUDE_DIRS "include" "../m16/include" REQUIRES mbedtls espressif__cjson)
target_compile_options(${COMPONENT_LIB} PRIVATE -fstack-usage -Wno-misleading-indentation)
