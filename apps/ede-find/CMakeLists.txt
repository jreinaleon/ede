cmake_minimum_required(VERSION 3.20)
project(ede-find VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# the commands and their output, with no window (tested by itself)
add_library(ede-find-core STATIC core/find.cpp)
target_include_directories(ede-find-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-find-core PUBLIC ede::edelib) # edelib/Handle.h

ede_program(ede-find SOURCES ede-find.cpp LIBS ede-find-core)
ede_translation_strings(ede-find.cpp)
ede_translations(DOMAIN ede-find DIR locale)
install(FILES ede-find.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_find tests/test_find.cpp)
  target_link_libraries(test_find PRIVATE ede-find-core)
  add_test(NAME find COMMAND test_find)
  set_tests_properties(find PROPERTIES TIMEOUT 60)
endif()
