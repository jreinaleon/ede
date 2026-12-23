cmake_minimum_required(VERSION 3.20)
project(ede-colorpicker VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# what is done with no window (tested by itself)
add_library(ede-colorpicker-core STATIC core/color.cpp)
target_include_directories(ede-colorpicker-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-colorpicker SOURCES ede-colorpicker.cpp LIBS ede-colorpicker-core)
ede_translation_strings(ede-colorpicker.cpp)
ede_translations(DOMAIN ede-colorpicker DIR locale)
install(FILES ede-colorpicker.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_color tests/test_color.cpp)
  target_link_libraries(test_color PRIVATE ede-colorpicker-core)
  add_test(NAME color COMMAND test_color)
  set_tests_properties(color PROPERTIES TIMEOUT 60)
endif()
