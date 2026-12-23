cmake_minimum_required(VERSION 3.20)
project(ede-diskusage VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

find_package(Threads REQUIRED)

# the reading of the folders, with no window (tested by itself)
add_library(ede-diskusage-core STATIC core/scan.cpp)
target_include_directories(ede-diskusage-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-diskusage-core PUBLIC ede::edelib) # edelib/Handle.h

ede_program(ede-diskusage SOURCES ede-diskusage.cpp LIBS ede-diskusage-core Threads::Threads)
ede_translation_strings(ede-diskusage.cpp)
ede_translations(DOMAIN ede-diskusage DIR locale)
install(FILES ede-diskusage.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_diskusage tests/test_scan.cpp)
  target_link_libraries(test_diskusage PRIVATE ede-diskusage-core)
  add_test(NAME diskusage COMMAND test_diskusage)
  set_tests_properties(diskusage PROPERTIES TIMEOUT 60)
endif()
