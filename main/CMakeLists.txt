set(BUILD_METADATA_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${BUILD_METADATA_DIR}")
execute_process(
    COMMAND /bin/sh -c "set -e; echo $(git describe --tags --always --dirty) $(date +%c)"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE BUILD_METADATA
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE BUILD_METADATA_RESULT
)
if(NOT BUILD_METADATA_RESULT EQUAL 0 OR BUILD_METADATA STREQUAL "")
    message(FATAL_ERROR "Could not capture build metadata during CMake configuration")
endif()
string(REPLACE "\\" "\\\\" BUILD_METADATA_ESCAPED "${BUILD_METADATA}")
string(REPLACE "\"" "\\\"" BUILD_METADATA_ESCAPED "${BUILD_METADATA_ESCAPED}")
file(WRITE "${BUILD_METADATA_DIR}/build_metadata.hpp"
     "#pragma once\n#define APP_BUILD_METADATA \"${BUILD_METADATA_ESCAPED}\"\n")

idf_component_register(SRCS "main.cpp" "wifi_lifecycle.cpp" "wifi_credentials.cpp" "local_console.cpp" "mqtt_settings.cpp" "mqtt_transport.cpp" "mqtt_logic.cpp"
                       INCLUDE_DIRS "${BUILD_METADATA_DIR}"
                       PRIV_REQUIRES console config_store io_driver acquisition block_filter heap esp_event esp_netif esp_wifi esp_driver_uart esp_system esp_hw_support espressif__mqtt mbedtls)
