cmake_minimum_required(VERSION 3.20)
project(ede-accessibility-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-accessibility-conf: screen reader, accessibility keys, magnifier and focus frame
set(_src ede-accessibility-conf.cpp)
ede_program(ede-accessibility-conf SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-accessibility-conf DIR locale)

install(FILES ede-accessibility-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
