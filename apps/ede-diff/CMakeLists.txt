cmake_minimum_required(VERSION 3.20)
project(ede-diff VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# the files and what diff says of them, with no window (tested by itself)
add_library(ede-diff-core STATIC core/diff.cpp)
target_include_directories(ede-diff-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-diff SOURCES ede-diff.cpp view.cpp LIBS ede-diff-core)
ede_translation_strings(ede-diff.cpp view.cpp)
ede_translations(DOMAIN ede-diff DIR locale)
install(FILES ede-diff.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_diff tests/test_diff.cpp)
  # the headers of edelib used here are complete by themselves
  target_link_libraries(test_diff PRIVATE ede-diff-core ede::edelib)
  add_test(NAME diff COMMAND test_diff)
  set_tests_properties(diff PROPERTIES TIMEOUT 120)
endif()
