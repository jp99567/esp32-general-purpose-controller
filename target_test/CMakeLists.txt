# M1.6 target checks: a separate ESP-IDF project, flashed only when the checks are run (it replaces the main application
# until the main firmware is flashed again). It reuses the repository's components, sdkconfig.defaults and partitions.csv,
# so it runs against the real 64 KiB NVS partition. See README.md "M1.6 target checks".
cmake_minimum_required(VERSION 3.22)

# Default build: the short check only (OQ-025 SKIPPED). Opt-in stress test: idf.py -DM16_OQ025_STRESS=ON set-target esp32
option(M16_OQ025_STRESS "Build the OQ-025 NVS stress test (opt-in, default OFF)" OFF)
set(_m16_defaults "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
if(M16_OQ025_STRESS)
    list(APPEND _m16_defaults "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults.stress")
endif()
set(SDKCONFIG_DEFAULTS "${_m16_defaults}")
set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/../components/board"
    "${CMAKE_CURRENT_LIST_DIR}/../components/block_filter"
    "${CMAKE_CURRENT_LIST_DIR}/../components/debounce"
    "${CMAKE_CURRENT_LIST_DIR}/../components/app_config"
    "${CMAKE_CURRENT_LIST_DIR}/../components/config_store")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(m16_nvs_checks)
