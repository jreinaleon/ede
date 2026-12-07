cmake_minimum_required(VERSION 3.20)
project(ede-glimmer VERSION 0.1.0 LANGUAGES CXX)

# Code editor for EDE, inspired by Glimmer.
# FLTK 1.4 is required; edelib is optional (EDE integration).

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "In-tree builds are not allowed; use cmake -S . -B <dir>")
endif()

include(GNUInstallDirs)
include(cmake/Dependencies.cmake)

configure_file(src/config.h.in "${CMAKE_BINARY_DIR}/config.h" @ONLY)

add_subdirectory(src)

include(CTest)
if(BUILD_TESTING)
  add_test(NAME version COMMAND ede-glimmer --version)
  set_tests_properties(version PROPERTIES
    PASS_REGULAR_EXPRESSION "ede-glimmer ${PROJECT_VERSION}")
endif()

message(STATUS "ede-glimmer ${PROJECT_VERSION}: FLTK ${FLTK_VERSION}, edelib: ${EDE_GLIMMER_EDELIB_STATUS}")
