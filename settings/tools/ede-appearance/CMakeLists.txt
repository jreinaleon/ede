cmake_minimum_required(VERSION 3.20)
project(ede-appearance VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-appearance: colors, widget scheme, font size and icon theme of EDE programs
set(_src ede-appearance.cpp Theme.cpp)
ede_program(ede-appearance SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-appearance DIR locale)

install(FILES ede-appearance.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

# Tests of the theme reader (no FLTK). With the directory of the installed themes as argument
# it also checks the themes of ede-data.
enable_testing()
add_executable(theme_test tests/theme_test.cpp Theme.cpp)
add_test(NAME ede-appearance-theme COMMAND theme_test)
