cmake_minimum_required(VERSION 3.20)
project(ede-charmap VERSION 2.99.0 LANGUAGES C CXX)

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
pkg_check_modules(PUGIXML REQUIRED IMPORTED_TARGET pugixml)

# The characters and their names, with no window (tested by itself)
add_library(ede-charmap-core STATIC core/chars.cpp)
target_include_directories(ede-charmap-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-charmap-core PRIVATE ede::edelib PkgConfig::PUGIXML)

ede_program(ede-charmap SOURCES ede-charmap.cpp LIBS ede-charmap-core PkgConfig::FONTCONFIG)
ede_translation_strings(ede-charmap.cpp)
ede_translations(DOMAIN ede-charmap DIR locale)
install(FILES ede-charmap.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_chars tests/test_chars.cpp)
  target_link_libraries(test_chars PRIVATE ede-charmap-core)
  add_test(NAME chars COMMAND test_chars)
  set_tests_properties(chars PROPERTIES TIMEOUT 60)
endif()
