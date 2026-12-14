cmake_minimum_required(VERSION 3.16)

# Firmware version (CHANGELOG.md). The 120 MHz PSRAM variant (sdkconfig.psram120) adds "-120MHz_ex".
set(PROJECT_VER "1.0.0")
if(SDKCONFIG_DEFAULTS MATCHES "psram120")
    string(APPEND PROJECT_VER "-120MHz_ex")
endif()
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(vdo_dashboard)
