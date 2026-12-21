cmake_minimum_required(VERSION 3.20)
project(ede-shortcuts-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-shortcuts-conf: keyboard shortcuts of the EDE compositor (the bindings table)
set(_src ede-shortcuts-conf.cpp)
ede_program(ede-shortcuts-conf SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-shortcuts-conf DIR locale)

install(FILES ede-shortcuts-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
