cmake_minimum_required(VERSION 3.20)
project(ede-screenshot VERSION 2.99.0 LANGUAGES C CXX)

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
add_library(ede-screenshot-core STATIC core/capture.cpp core/record.cpp)
target_include_directories(ede-screenshot-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
# edelib's header-only helpers
target_link_libraries(ede-screenshot-core PRIVATE ede::edelib)

ede_program(ede-screenshot SOURCES ede-screenshot.cpp LIBS ede-screenshot-core)
ede_translation_strings(ede-screenshot.cpp)
ede_translations(DOMAIN ede-screenshot DIR locale)
install(FILES ede-screenshot.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_capture tests/test_capture.cpp)
  target_link_libraries(test_capture PRIVATE ede-screenshot-core ede::edelib)
  add_test(NAME capture COMMAND test_capture)
  set_tests_properties(capture PROPERTIES TIMEOUT 60)
endif()
