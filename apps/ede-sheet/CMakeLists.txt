cmake_minimum_required(VERSION 3.20)
project(ede-sheet VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
# csv and formulas
if(NOT TARGET ede::edesheet)
  find_package(ede-office-core REQUIRED)
endif()
# reading and writing text files
if(NOT TARGET ede::editor)
  find_package(ede-editor-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

option(EDE_SHEET_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_SHEET_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# the sheet, its file and what can be undone, with no window (tested by itself)
add_library(ede-sheet-core STATIC core/model.cpp)
target_include_directories(ede-sheet-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-sheet-core PUBLIC ede::edesheet ede::editor)

ede_program(ede-sheet SOURCES ede-sheet.cpp grid.cpp LIBS ede-sheet-core)
ede_translation_strings(ede-sheet.cpp grid.cpp core/model.cpp)
ede_translations(DOMAIN ede-sheet DIR locale)
install(FILES ede-sheet.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_model tests/test_model.cpp)
  target_link_libraries(test_model PRIVATE ede-sheet-core)
  add_test(NAME model COMMAND test_model)
  set_tests_properties(model PROPERTIES TIMEOUT 120)
endif()
