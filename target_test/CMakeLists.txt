# M1.6 target checks: a separate ESP-IDF project, flashed only when the checks are run (it replaces the main application
# until the main firmware is flashed again). It reuses the repository's components, sdkconfig.defaults and partitions.csv,
# so it runs against the real 64 KiB NVS partition. See README.md "M1.6 target checks".
cmake_minimum_required(VERSION 3.22)

set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/../components/board"
    "${CMAKE_CURRENT_LIST_DIR}/../components/block_filter"
    "${CMAKE_CURRENT_LIST_DIR}/../components/debounce"
    "${CMAKE_CURRENT_LIST_DIR}/../components/app_config"
    "${CMAKE_CURRENT_LIST_DIR}/../components/config_store")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(m16_nvs_checks)
