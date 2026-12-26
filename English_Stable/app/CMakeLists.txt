cmake_minimum_required(VERSION 3.16)
# M13-C1: fixed local dependencies; short-name bridges live in app/components.
# Keep Component Manager disabled: no registry access or package updates.
set(ENV{IDF_COMPONENT_MANAGER} "0")
set(WKWS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." CACHE PATH "Existing WearableKWS G: root")
get_filename_component(WKWS_ROOT "${WKWS_ROOT}" ABSOLUTE)
set(EXTRA_COMPONENT_DIRS
    "${WKWS_ROOT}/firmware/software_app/managed_components/espressif__esp-sr"
    "${WKWS_ROOT}/firmware/software_app/managed_components/espressif__cjson"
    "${WKWS_ROOT}/firmware/software_app/managed_components/espressif__esp-dl"
    "${WKWS_ROOT}/firmware/software_app/managed_components/espressif__dl_fft"
    "${WKWS_ROOT}/firmware/software_app/managed_components/espressif__esp_new_jpeg"
 )
foreach(component_dir IN LISTS EXTRA_COMPONENT_DIRS)
    if(NOT EXISTS "${component_dir}/CMakeLists.txt")
        message(FATAL_ERROR "Missing local dependency: ${component_dir}; do not download automatically")
    endif()
endforeach()
option(M19_DIAG_NO_TELEGRAM "Diagnostic: block all Telegram outbound" ON)
set(COMPONENTS main)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(wkws_m15_mn7_en)
