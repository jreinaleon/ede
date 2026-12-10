cmake_minimum_required(VERSION 3.20)
project(ede-appearance VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-appearance: colors, widget scheme, font size and icon theme of EDE programs
set(_src ede-appearance.cpp)
ede_program(ede-appearance SOURCES ${_src})
ede_translation_strings(${_src})

install(FILES ede-appearance.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
