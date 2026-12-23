cmake_minimum_required(VERSION 3.20)
project(ede-writer VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core, ede-editor-core and ede-office-core. Inside a bigger
# tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT TARGET ede::editor)
  find_package(ede-editor-core REQUIRED)
endif()
if(NOT TARGET ede::edemark)
  find_package(ede-office-core REQUIRED)
endif()
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PANGOCAIRO REQUIRED IMPORTED_TARGET pangocairo cairo-pdf)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra)

option(EDE_WRITER_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_WRITER_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# what the menus do to the text, with no window (tested by itself)
add_library(ede-writer-core STATIC core/export.cpp core/format.cpp)
target_include_directories(ede-writer-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-writer-core PUBLIC ede::fltk PRIVATE PkgConfig::PANGOCAIRO)

ede_program(ede-writer SOURCES ede-writer.cpp preview.cpp
            LIBS ede-writer-core ede::editor ede::edemark Threads::Threads)
ede_translation_strings(ede-writer.cpp)
ede_translations(DOMAIN ede-writer DIR locale)
install(FILES ede-writer.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_format tests/test_format.cpp)
  target_link_libraries(test_format PRIVATE ede-writer-core ede::edemark)
  add_test(NAME format COMMAND test_format)
  add_executable(test_export tests/test_export.cpp)
  target_link_libraries(test_export PRIVATE ede-writer-core ede::edemark)
  add_test(NAME export COMMAND test_export)
endif()
