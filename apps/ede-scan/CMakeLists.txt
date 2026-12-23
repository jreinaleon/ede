cmake_minimum_required(VERSION 3.20)
project(ede-scan VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

find_package(JPEG REQUIRED)
find_package(PNG REQUIRED)
find_package(ZLIB REQUIRED)

# scanimage's answers and the files written, with no window (tested by itself)
add_library(ede-scan-core STATIC core/scan.cpp core/save.cpp)
target_include_directories(ede-scan-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-scan-core PRIVATE JPEG::JPEG PNG::PNG ZLIB::ZLIB)

ede_program(ede-scan SOURCES ede-scan.cpp LIBS ede-scan-core)
ede_translation_strings(ede-scan.cpp)
ede_translations(DOMAIN ede-scan DIR locale)
install(FILES ede-scan.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_scan tests/test_scan.cpp)
  target_link_libraries(test_scan PRIVATE ede-scan-core)
  add_test(NAME scan COMMAND test_scan)
  # without scanimage or its test backend the part that scans is skipped
  set_tests_properties(scan PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
