idf_component_register(SRCS "main.c" "wifi.c" "mqtt.c"
                       INCLUDE_DIRS "."
                       REQUIRES esp_driver_gpio esp_driver_i2c esp_wifi esp_netif esp_event nvs_flash espressif__mqtt esp_timer)

# Wi-Fi credentials come from a git-ignored file at the project root, in the
# format "ID:<ssid>\nPASSWORD:<password>". They are written to a generated
# header in the build directory, so they never end up in the source tree.
set(WIFI_CREDS_FILE "${PROJECT_DIR}/dados-acesso-wifi.txt")
if(NOT EXISTS "${WIFI_CREDS_FILE}")
    message(FATAL_ERROR "Missing ${WIFI_CREDS_FILE} (format: ID:<ssid> / PASSWORD:<password>)")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WIFI_CREDS_FILE}")

file(STRINGS "${WIFI_CREDS_FILE}" _wifi_lines)
foreach(_line IN LISTS _wifi_lines)
    string(REGEX REPLACE "\r$" "" _line "${_line}")
    if(_line MATCHES "^ID:(.*)$")
        set(_wifi_ssid "${CMAKE_MATCH_1}")
    elseif(_line MATCHES "^PASSWORD:(.*)$")
        set(_wifi_pass "${CMAKE_MATCH_1}")
    endif()
endforeach()
if(NOT DEFINED _wifi_ssid OR NOT DEFINED _wifi_pass)
    message(FATAL_ERROR "${WIFI_CREDS_FILE} must have an ID: line and a PASSWORD: line")
endif()

# Escape for a C string literal.
foreach(_v _wifi_ssid _wifi_pass)
    string(REPLACE "\\" "\\\\" ${_v} "${${_v}}")
    string(REPLACE "\"" "\\\"" ${_v} "${${_v}}")
endforeach()

set(_gen_dir "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(CONFIGURE OUTPUT "${_gen_dir}/wifi_credentials.h" CONTENT
"/* Generated from dados-acesso-wifi.txt. Do not edit or commit. */
#pragma once
#define WIFI_SSID \"${_wifi_ssid}\"
#define WIFI_PASSWORD \"${_wifi_pass}\"
" @ONLY)
target_include_directories(${COMPONENT_LIB} PRIVATE "${_gen_dir}")
