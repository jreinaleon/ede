cmake_minimum_required(VERSION 3.20)
project(ede-sysinfo VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# What is read about the computer, with no window (tested by itself)
add_library(ede-sysinfo-core STATIC core/info.cpp)
target_include_directories(ede-sysinfo-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-sysinfo SOURCES ede-sysinfo.cpp LIBS ede-sysinfo-core)
ede_translation_strings(ede-sysinfo.cpp)
ede_translations(DOMAIN ede-sysinfo DIR locale)
install(FILES ede-sysinfo.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_info tests/test_info.cpp)
  target_link_libraries(test_info PRIVATE ede-sysinfo-core)
  add_test(NAME info COMMAND test_info)
  set_tests_properties(info PROPERTIES TIMEOUT 60)
endif()
