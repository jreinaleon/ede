cmake_minimum_required(VERSION 3.20)
project(ede-fonts VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FONTCONFIG REQUIRED IMPORTED_TARGET fontconfig)
pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
pkg_check_modules(PANGO REQUIRED IMPORTED_TARGET pangocairo pangoft2)

# The fonts and their files, with no window (tested by itself)
add_library(ede-fonts-core STATIC core/fonts.cpp)
target_include_directories(ede-fonts-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-fonts-core PUBLIC PkgConfig::FONTCONFIG PRIVATE PkgConfig::FREETYPE)

ede_program(ede-fonts SOURCES ede-fonts.cpp sample.cpp LIBS ede-fonts-core PkgConfig::PANGO)
ede_translation_strings(ede-fonts.cpp sample.cpp)
ede_translations(DOMAIN ede-fonts DIR locale)
install(FILES ede-fonts.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_fonts tests/test_fonts.cpp)
  target_link_libraries(test_fonts PRIVATE ede-fonts-core)
  add_test(NAME fonts COMMAND test_fonts)
  set_tests_properties(fonts PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
endif()
