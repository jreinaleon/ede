cmake_minimum_required(VERSION 3.20)
project(ede-printers VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

find_package(PkgConfig REQUIRED)
pkg_check_modules(CUPS IMPORTED_TARGET cups)
if(NOT CUPS_FOUND)
  # CUPS before 2.4.8 has no cups.pc
  find_package(Cups REQUIRED)
  add_library(PkgConfig::CUPS INTERFACE IMPORTED)
  set_target_properties(PkgConfig::CUPS PROPERTIES INTERFACE_LINK_LIBRARIES "${CUPS_LIBRARIES}"
                        INTERFACE_INCLUDE_DIRECTORIES "${CUPS_INCLUDE_DIRS}")
endif()
find_package(Threads REQUIRED)

# The talk with CUPS, with no window (tested by itself)
add_library(ede-printers-core STATIC core/printers.cpp)
target_include_directories(ede-printers-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-printers-core PUBLIC PkgConfig::CUPS)

set(sources ede-printers.cpp add-dialog.cpp options-dialog.cpp worker.cpp)
ede_program(ede-printers SOURCES ${sources} LIBS ede-printers-core Threads::Threads)
ede_translation_strings(${sources})
ede_translations(DOMAIN ede-printers DIR locale)
install(FILES ede-printers.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_printers tests/test_printers.cpp)
  target_link_libraries(test_printers PRIVATE ede-printers-core)
  add_test(NAME printers COMMAND test_printers)
endif()
