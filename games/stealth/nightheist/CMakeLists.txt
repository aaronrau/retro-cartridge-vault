cmake_minimum_required(VERSION 3.16)
set(PROJECT_VER "1.0.0")
# Board support, 8-bit pixel helpers, and Retro Cartridge Library SDK are shared by all games.
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../common/components")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(nightheist)
