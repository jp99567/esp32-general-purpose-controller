# Host tests of pure C++ logic: no ESP-IDF build, no hardware.
# Test framework: Unity 2.6.0, taken from the installed ESP-IDF (DECISIONS.md P-022).
# Run with host_test/run.sh from an activated ESP-IDF shell.
cmake_minimum_required(VERSION 3.22)
project(host_test C CXX)

if(NOT DEFINED ENV{IDF_PATH})
    message(FATAL_ERROR "IDF_PATH is not set: activate ESP-IDF first (see README.md).")
endif()

# Portable C++ for platform-independent code (DECISIONS.md C-033). The target
# build uses -std=gnu++26; the host compiler may be older, so C++20 is used here.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(UNITY_DIR $ENV{IDF_PATH}/components/unity/unity/src)
if(NOT EXISTS ${UNITY_DIR}/unity.c)
    message(FATAL_ERROR "Unity not found in the ESP-IDF installation: ${UNITY_DIR}")
endif()

# Real cJSON, fetched by the Component Manager into managed_components/
# (DECISIONS.md C-034, P-023). Run `idf.py reconfigure` once if it is missing.
set(CJSON_DIR ${CMAKE_CURRENT_LIST_DIR}/../managed_components/espressif__cjson/cJSON)
if(NOT EXISTS ${CJSON_DIR}/cJSON.c)
    message(FATAL_ERROR "cJSON sources not found in ${CJSON_DIR}: run `idf.py reconfigure` in the repository root first.")
endif()

add_library(unity STATIC ${UNITY_DIR}/unity.c)
target_include_directories(unity PUBLIC ${UNITY_DIR})

add_library(cjson STATIC ${CJSON_DIR}/cJSON.c)
target_include_directories(cjson PUBLIC ${CJSON_DIR})

enable_testing()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME test_provisioning_installer COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_LIST_DIR}/test_provisioning_installer.py)

# One executable per test file; each file has its own main() using Unity.
function(add_host_test name)
    add_executable(${name} ${ARGN})
    target_link_libraries(${name} PRIVATE unity)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

add_host_test(test_smoke test_smoke.cpp)
target_link_libraries(test_smoke PRIVATE cjson)
add_host_test(test_mqtt_fragment test_mqtt_fragment.cpp)
add_host_test(test_wifi_retry test_wifi_retry.cpp)
add_host_test(test_mqtt_logic test_mqtt_logic.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/mqtt_logic.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/publication.cpp)
target_include_directories(test_mqtt_logic PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/include)
add_host_test(test_mqtt_transport test_mqtt_transport.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/mqtt_transport.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../main/mqtt_logic.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/publication.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/config_store.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/app_config.cpp)
target_link_libraries(test_mqtt_transport PRIVATE cjson)
add_test(NAME test_mqtt_transport_reboot_timeout COMMAND test_mqtt_transport timeout)
target_include_directories(test_mqtt_transport PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_mqtt ${CMAKE_CURRENT_LIST_DIR}/fake_wifi_lifecycle
                           ${CMAKE_CURRENT_LIST_DIR}/fake_console_idf ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../components/acquisition/include ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/debounce/include)
add_host_test(test_wifi_credentials test_wifi_credentials.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/wifi_credentials.cpp)
target_include_directories(test_wifi_credentials PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_console_idf ${CMAKE_CURRENT_LIST_DIR}/fake_idf)
add_host_test(test_wifi_lifecycle test_wifi_lifecycle.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/wifi_lifecycle.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../main/wifi_credentials.cpp)
target_include_directories(test_wifi_lifecycle PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_wifi_lifecycle
                           ${CMAKE_CURRENT_LIST_DIR}/fake_console_idf ${CMAKE_CURRENT_LIST_DIR}/fake_idf)
add_test(NAME test_wifi_lifecycle_configured COMMAND test_wifi_lifecycle configured)
add_host_test(test_provisioning_credentials test_provisioning_credentials.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/provisioning_credentials.cpp)
target_include_directories(test_provisioning_credentials PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/include ${CMAKE_CURRENT_LIST_DIR}/../components/debounce/include)
add_host_test(test_mqtt_settings test_mqtt_settings.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/mqtt_settings.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/app_config.cpp)
target_include_directories(test_mqtt_settings PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/include ${CMAKE_CURRENT_LIST_DIR}/../components/debounce/include)
target_link_libraries(test_mqtt_settings PRIVATE cjson)
add_host_test(test_local_console test_local_console.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/local_console.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../main/mqtt_settings.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/app_config.cpp
              $ENV{IDF_PATH}/components/console/split_argv.c)
target_include_directories(test_local_console PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_console_idf ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/fake_build_metadata
                           ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include ${CMAKE_CURRENT_LIST_DIR}/../components/app_config/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/debounce/include)
target_link_libraries(test_local_console PRIVATE cjson)

# Board definition (components/board): header-only, platform-independent.
add_host_test(test_board test_board.cpp)
target_include_directories(test_board PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../components/board/include)

# ADC block filter (components/block_filter): the host test compiles the very same source file that the
# ESP-IDF target build compiles as the `block_filter` component.
set(BLOCK_FILTER_DIR ${CMAKE_CURRENT_LIST_DIR}/../components/block_filter)
add_host_test(test_block_filter test_block_filter.cpp ${BLOCK_FILTER_DIR}/block_filter.cpp)
target_include_directories(test_block_filter PRIVATE ${BLOCK_FILTER_DIR}/include)

# Filter parameter validation (M1.2) lives in block_filter.hpp; this test also constructs the filter from validated values.
add_host_test(test_filter_params test_filter_params.cpp ${BLOCK_FILTER_DIR}/block_filter.cpp)
target_include_directories(test_filter_params PRIVATE ${BLOCK_FILTER_DIR}/include)

# Publication threshold and baseline tracking (M1.3): publication.cpp is the component's own source file.
add_host_test(test_publication test_publication.cpp ${BLOCK_FILTER_DIR}/publication.cpp ${BLOCK_FILTER_DIR}/block_filter.cpp)
target_include_directories(test_publication PRIVATE ${BLOCK_FILTER_DIR}/include)

# Digital input debounce (M1.4): the component's own debounce.cpp. -O2 keeps the 2.1e9-scan boundary test fast.
set(DEBOUNCE_DIR ${CMAKE_CURRENT_LIST_DIR}/../components/debounce)
add_host_test(test_debounce test_debounce.cpp ${DEBOUNCE_DIR}/debounce.cpp)
target_include_directories(test_debounce PRIVATE ${DEBOUNCE_DIR}/include)
target_compile_options(test_debounce PRIVATE -O2)

# Configuration schema (M1.5): app_config.cpp with the real cJSON, the board table and the filter/debounce validators.
set(APP_CONFIG_DIR ${CMAKE_CURRENT_LIST_DIR}/../components/app_config)
set(ACQUISITION_DIR ${CMAKE_CURRENT_LIST_DIR}/../components/acquisition)
add_host_test(test_acquisition_core test_acquisition_core.cpp ${ACQUISITION_DIR}/acquisition_core.cpp
              ${BLOCK_FILTER_DIR}/block_filter.cpp ${DEBOUNCE_DIR}/debounce.cpp)
target_include_directories(test_acquisition_core PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf ${ACQUISITION_DIR}/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
add_host_test(test_acquisition_runtime test_acquisition_runtime.cpp ${ACQUISITION_DIR}/acquisition.cpp
              ${ACQUISITION_DIR}/acquisition_core.cpp ${BLOCK_FILTER_DIR}/block_filter.cpp ${DEBOUNCE_DIR}/debounce.cpp)
target_include_directories(test_acquisition_runtime PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf ${ACQUISITION_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
add_host_test(test_io_manager test_io_manager.cpp ${ACQUISITION_DIR}/io_manager.cpp)
target_include_directories(test_io_manager PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf ${ACQUISITION_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
add_host_test(test_startup test_startup.cpp ${CMAKE_CURRENT_LIST_DIR}/../main/main.cpp)
target_include_directories(test_startup PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf ${ACQUISITION_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include
                           ${APP_CONFIG_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
add_test(NAME test_startup_invalid COMMAND test_startup invalid)
add_test(NAME test_startup_nvs_error COMMAND test_startup nvs_error)
add_test(NAME test_startup_driver_error COMMAND test_startup driver_error)
add_test(NAME test_startup_wifi_error COMMAND test_startup wifi_error)

add_host_test(test_config test_config.cpp ${APP_CONFIG_DIR}/app_config.cpp)
target_include_directories(test_config PRIVATE ${APP_CONFIG_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_config PRIVATE cjson)

# Configuration persistence logic (M1.6) against a fake storage; nvs_storage.cpp is target-only and is not compiled here.
set(CONFIG_STORE_DIR ${CMAKE_CURRENT_LIST_DIR}/../components/config_store)
add_host_test(test_config_store test_config_store.cpp ${CONFIG_STORE_DIR}/config_store.cpp ${APP_CONFIG_DIR}/app_config.cpp)
target_include_directories(test_config_store PRIVATE ${CONFIG_STORE_DIR}/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_config_store PRIVATE cjson)

# PWM resource validation (M2.1): shared pair, capacity limit and the LEDC achievability rule.
add_host_test(test_pwm_resources test_pwm_resources.cpp ${APP_CONFIG_DIR}/app_config.cpp)
target_include_directories(test_pwm_resources PRIVATE ${APP_CONFIG_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_pwm_resources PRIVATE cjson)

add_host_test(test_digital_driver test_digital_driver.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/digital.cpp)
target_include_directories(test_digital_driver PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include)

add_host_test(test_pwm_driver test_pwm_driver.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/pwm.cpp)
target_include_directories(test_pwm_driver PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include)

add_host_test(test_adc_driver test_adc_driver.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/adc.cpp)
target_include_directories(test_adc_driver PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include)

add_host_test(test_io_bench_cases test_io_bench_cases.cpp ${APP_CONFIG_DIR}/app_config.cpp)
target_include_directories(test_io_bench_cases PRIVATE ${CMAKE_CURRENT_LIST_DIR}/../io_bench/main ${APP_CONFIG_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/board/include ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_io_bench_cases PRIVATE cjson)

add_host_test(test_io_bench_runtime test_io_bench_runtime.cpp ${CMAKE_CURRENT_LIST_DIR}/../io_bench/main/main.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/digital.cpp ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/pwm.cpp
              ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/adc.cpp
              ${APP_CONFIG_DIR}/app_config.cpp)
target_include_directories(test_io_bench_runtime PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../io_bench/main ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include
                           ${APP_CONFIG_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_io_bench_runtime PRIVATE cjson)
add_test(NAME test_io_bench_pwm_default COMMAND test_io_bench_runtime default)
add_test(NAME test_io_bench_pwm_nondefault COMMAND test_io_bench_runtime nondefault)
add_test(NAME test_io_bench_init_error COMMAND test_io_bench_runtime error)
add_test(NAME test_io_bench_gpio_init_error COMMAND test_io_bench_runtime gpioerror)
add_test(NAME test_io_bench_adc COMMAND test_io_bench_runtime adc)
add_test(NAME test_io_bench_divider COMMAND test_io_bench_runtime divider)
add_test(NAME test_io_bench_adc_init_error COMMAND test_io_bench_runtime adcerror)
add_host_test(test_bench_diagnostics test_bench_diagnostics.cpp ${CMAKE_CURRENT_LIST_DIR}/../io_bench/main/diagnostics.cpp
              ${APP_CONFIG_DIR}/app_config.cpp)
target_compile_definitions(test_bench_diagnostics PRIVATE CONFIG_M2_BENCH_DIAGNOSTICS=1)
target_include_directories(test_bench_diagnostics PRIVATE ${CMAKE_CURRENT_LIST_DIR}/fake_idf
                           ${CMAKE_CURRENT_LIST_DIR}/../io_bench/main ${ACQUISITION_DIR}/include
                           ${CMAKE_CURRENT_LIST_DIR}/../components/config_store/include ${CMAKE_CURRENT_LIST_DIR}/../components/io_driver/include
                           ${APP_CONFIG_DIR}/include ${CMAKE_CURRENT_LIST_DIR}/../components/board/include
                           ${BLOCK_FILTER_DIR}/include ${DEBOUNCE_DIR}/include)
target_link_libraries(test_bench_diagnostics PRIVATE cjson)
add_test(NAME test_bench_storage_cancel COMMAND test_bench_diagnostics cancel)
add_test(NAME test_bench_storage_valid COMMAND test_bench_diagnostics valid)
add_test(NAME test_bench_storage_invalid COMMAND test_bench_diagnostics invalid)
add_test(NAME test_bench_storage_preserved COMMAND test_bench_diagnostics preserved)
add_test(NAME test_bench_validation COMMAND test_bench_diagnostics validation)
set_tests_properties(test_bench_storage_preserved PROPERTIES PASS_REGULAR_EXPRESSION "BENCH invalid bytes preserved")
set_tests_properties(test_bench_validation PROPERTIES PASS_REGULAR_EXPRESSION "BENCH VALIDATION PASS" FAIL_REGULAR_EXPRESSION "BENCH VALIDATION.*FAIL")
set_tests_properties(test_io_bench_runtime PROPERTIES PASS_REGULAR_EXPRESSION "BENCH INPUT D4 = 1")
set_tests_properties(test_io_bench_pwm_default PROPERTIES PASS_REGULAR_EXPRESSION "BENCH PWM D25 duty 1024 rejected: ESP_ERR_INVALID_ARG")
set_tests_properties(test_io_bench_pwm_nondefault PROPERTIES PASS_REGULAR_EXPRESSION "BENCH PWM D25 duty 4096 rejected: ESP_ERR_INVALID_ARG")
set_tests_properties(test_io_bench_init_error PROPERTIES PASS_REGULAR_EXPRESSION "BENCH ERROR PWM initialization" FAIL_REGULAR_EXPRESSION "BENCH READY")
set_tests_properties(test_io_bench_gpio_init_error PROPERTIES PASS_REGULAR_EXPRESSION "BENCH ERROR Digital initialization" FAIL_REGULAR_EXPRESSION "BENCH READY")
set_tests_properties(test_io_bench_adc PROPERTIES PASS_REGULAR_EXPRESSION "BENCH ADC D34 = 456")
set_tests_properties(test_io_bench_divider PROPERTIES PASS_REGULAR_EXPRESSION "BENCH ADC D34 = 456" FAIL_REGULAR_EXPRESSION "BENCH ADC D32|BENCH ADC D33")
set_tests_properties(test_io_bench_adc_init_error PROPERTIES PASS_REGULAR_EXPRESSION "BENCH ERROR ADC initialization" FAIL_REGULAR_EXPRESSION "BENCH READY")

# Deliberately failing test, to demonstrate that failures give a non-zero exit.
option(HOST_TEST_DEMO_FAIL "Also build a test that always fails" OFF)
if(HOST_TEST_DEMO_FAIL)
    add_host_test(test_demo_fail test_demo_fail.cpp)
endif()
