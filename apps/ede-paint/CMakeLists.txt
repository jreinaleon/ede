cmake_minimum_required(VERSION 3.20)
project(ede-paint VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(_src ede-paint.cpp)
ede_program(ede-paint SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-paint DIR locale)

install(FILES ede-paint.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
