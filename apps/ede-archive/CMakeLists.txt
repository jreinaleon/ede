cmake_minimum_required(VERSION 3.20)
project(ede-archive VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# Formats, listings, commands and the moving of what is extracted, with no window (tested by itself)
add_library(ede-archive-core STATIC core/archive.cpp core/job.cpp)
target_include_directories(ede-archive-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-archive-core PUBLIC ede::edelib) # edelib/Handle.h

ede_program(ede-archive SOURCES ede-archive.cpp LIBS ede-archive-core)
ede_translation_strings(ede-archive.cpp)
ede_translations(DOMAIN ede-archive DIR locale)
install(FILES ede-archive.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_archive tests/test_archive.cpp)
  target_link_libraries(test_archive PRIVATE ede-archive-core)
  add_test(NAME archive COMMAND test_archive)
  set_tests_properties(archive PROPERTIES TIMEOUT 120)
endif()
