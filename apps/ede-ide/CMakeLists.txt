cmake_minimum_required(VERSION 3.20)
project(ede-ide VERSION 2.99.0 LANGUAGES CXX)

# Code editor for EDE, inspired by Glimmer (formerly ede-glimmer).
# It builds in two ways, like ede-calc:
#  - with EDE's rules (ede-core installed, or inside the EDE tree): EDE's FLTK, edelib for the
#    preferred terminal, and the third digit of the version from git;
#  - on its own, against any FLTK 1.4 (fltk-config): plain CMake, no edelib, third digit 0.

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "In-tree builds are not allowed; use cmake -S . -B <dir>")
endif()

if(NOT COMMAND ede_program)
  find_package(ede-core QUIET)
endif()

include(GNUInstallDirs)
include(cmake/Dependencies.cmake)

# The editor base. With ede-core it is installed like any library; a plain build takes it from
# the folder next to this one in the EDE tree.
if(TARGET ede::fltk)
  if(NOT TARGET ede::editor)
    find_package(ede-editor-core REQUIRED)
  endif()
else()
  set(EDE_EDITOR_SANITIZE ${EDE_IDE_SANITIZE})
  set(_ede_ide_testing ${BUILD_TESTING})
  set(BUILD_TESTING OFF)
  add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/../../base/ede-editor-core" ede-editor-core)
  set(BUILD_TESTING ${_ede_ide_testing})
endif()

option(EDE_IDE_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_IDE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# What "ede-ide --version" prints (x.y.z) and what the About box shows (x.y).
if(EDE_VERSION)
  set(EDE_IDE_PROGRAM_VERSION "${EDE_VERSION}")
  set(EDE_IDE_SERIES "${EDE_SERIES}")
else()
  set(EDE_IDE_PROGRAM_VERSION "${PROJECT_VERSION}")
  set(EDE_IDE_SERIES "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}")
endif()

# Data paths compiled into the program (see src/core/Paths.cpp).
set(EDE_IDE_DATA_DIR "${CMAKE_INSTALL_FULL_DATADIR}/ede-ide")
set(EDE_IDE_SOURCE_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/data")
set(EDE_IDE_BUILD_DIR "${CMAKE_CURRENT_BINARY_DIR}")
configure_file(src/config.h.in "${CMAKE_CURRENT_BINARY_DIR}/ede-ide-config.h" @ONLY)

add_subdirectory(src)
add_subdirectory(data)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

if(EDE_IDE_FLTK_WAYLAND)
  set(_wayland "yes")
else()
  set(_wayland "no")
endif()
message(STATUS "ede-ide ${EDE_IDE_PROGRAM_VERSION}: FLTK ${FLTK_VERSION}, edelib: ${EDE_IDE_EDELIB_STATUS}, Wayland: ${_wayland}")
