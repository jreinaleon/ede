cmake_minimum_required(VERSION 3.20)
project(ede-input-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-input-conf: mouse, touchpad and cursor of the EDE compositor (pointer.*, touchpad.*, cursor.*)
set(_src ede-input-conf.cpp)
ede_program(ede-input-conf SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-input-conf DIR locale)

install(FILES ede-input-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
