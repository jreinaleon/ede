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

option(EDE_GLIMMER_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_GLIMMER_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# Data paths compiled into the program (see src/core/Paths.cpp).
set(EDE_GLIMMER_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/ede-glimmer")
set(EDE_GLIMMER_SOURCE_DATA_DIR "${CMAKE_SOURCE_DIR}/data")
set(EDE_GLIMMER_BUILD_DIR "${CMAKE_BINARY_DIR}")
configure_file(src/config.h.in "${CMAKE_BINARY_DIR}/config.h" @ONLY)

add_subdirectory(src)
add_subdirectory(data)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

if(EDE_GLIMMER_FLTK_WAYLAND)
  set(_wayland "yes")
else()
  set(_wayland "no")
endif()
message(STATUS "ede-glimmer ${PROJECT_VERSION}: FLTK ${FLTK_VERSION}, edelib: ${EDE_GLIMMER_EDELIB_STATUS}, regex: ${EDE_GLIMMER_REGEX_STATUS}, Wayland: ${_wayland}")
