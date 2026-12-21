cmake_minimum_required(VERSION 3.20)
project(ede-about VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-about (mirrors ede-about/Jamfile)
set(_src ede-about.cpp)
ede_program(ede-about SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-about DIR locale)

install(FILES ede-about.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
