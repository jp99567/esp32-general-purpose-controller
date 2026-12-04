cmake_minimum_required(VERSION 3.22)

set(SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults;${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")
set(EXTRA_COMPONENT_DIRS
    "${CMAKE_CURRENT_LIST_DIR}/../components/board"
    "${CMAKE_CURRENT_LIST_DIR}/../components/block_filter"
    "${CMAKE_CURRENT_LIST_DIR}/../components/debounce"
    "${CMAKE_CURRENT_LIST_DIR}/../components/app_config"
    "${CMAKE_CURRENT_LIST_DIR}/../components/io_driver"
    "${CMAKE_CURRENT_LIST_DIR}/../components/config_store"
    "${CMAKE_CURRENT_LIST_DIR}/../components/acquisition")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(io_bench)
