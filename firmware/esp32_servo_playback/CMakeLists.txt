cmake_minimum_required(VERSION 3.22)

set(PROJECT_VER "1.0.58-dev")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
idf_build_set_property(MINIMAL_BUILD ON)
project(esp32_ota)
