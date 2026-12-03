cmake_minimum_required(VERSION 3.16)

set(PROJECT_VER "2.0.0")

# Lokalne skrivnosti (WiFi, OTA žeton) so v sdkconfig.secrets, ki ni v gitu.
# Upoštevajo se ob prvem generiranju sdkconfig; kasneje jih spreminjaš z `idf.py menuconfig`.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.secrets")
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults;sdkconfig.secrets")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(claude_limit_display)
