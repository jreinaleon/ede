cmake_minimum_required(VERSION 3.20)
project(ede-dialog VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-dialog (mirrors ede-dialog/Jamfile)
set(_src ede-dialog.cpp)
ede_program(ede-dialog SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-dialog DIR locale)
ede_manual(ede-dialog.txt)
