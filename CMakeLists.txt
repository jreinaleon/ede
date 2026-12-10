cmake_minimum_required(VERSION 3.20)
project(ede-keyboard-conf VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-keyboard-conf: keyboard layout of the labwc session (XKB_DEFAULT_LAYOUT)
set(_src ede-keyboard-conf.cpp)
ede_program(ede-keyboard-conf SOURCES ${_src})
ede_translation_strings(${_src})

install(FILES ede-keyboard-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
