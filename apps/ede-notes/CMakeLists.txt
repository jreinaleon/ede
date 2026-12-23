cmake_minimum_required(VERSION 3.20)
project(ede-notes VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# the notes on disk, with no window (tested by itself)
add_library(ede-notes-core STATIC core/notes.cpp)
target_include_directories(ede-notes-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-notes-core PRIVATE ede::edelib)

ede_program(ede-notes SOURCES ede-notes.cpp LIBS ede-notes-core)
ede_translation_strings(ede-notes.cpp)
ede_translations(DOMAIN ede-notes DIR locale)
install(FILES ede-notes.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_notes tests/test_notes.cpp)
  target_link_libraries(test_notes PRIVATE ede-notes-core)
  add_test(NAME notes COMMAND test_notes)
  set_tests_properties(notes PROPERTIES TIMEOUT 60)
endif()
