cmake_minimum_required(VERSION 3.20)
project(ede-web VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(PkgConfig REQUIRED)
# 2.54: the first WPE with a stable WPEPlatform API
pkg_check_modules(WPE REQUIRED IMPORTED_TARGET wpe-webkit-2.0>=2.54 wpe-platform-2.0>=2.54)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# Addresses, bookmarks and history, with no window and no engine (tested by itself)
add_library(ede-web-core STATIC core/address.cpp core/library.cpp)
target_include_directories(ede-web-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-web SOURCES ede-web.cpp engine/engine_wpe.cpp LIBS ede-web-core PkgConfig::WPE)
target_include_directories(ede-web PRIVATE engine)
ede_translation_strings(ede-web.cpp engine/engine_wpe.cpp)
ede_translations(DOMAIN ede-web DIR locale)
install(FILES ede-web.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_web_core tests/test_core.cpp)
  target_link_libraries(test_web_core PRIVATE ede-web-core)
  add_test(NAME web-core COMMAND test_web_core)
endif()
