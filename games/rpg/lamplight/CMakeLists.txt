cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.2.0")
# Board support, the SAM voice and the 8-bit pixel helpers are shared by all the games.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../common/components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(lamplight)
