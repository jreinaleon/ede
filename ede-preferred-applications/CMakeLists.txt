cmake_minimum_required(VERSION 3.20)
project(ede-preferred-applications VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-preferred-applications (mirrors ede-preferred-applications/Jamfile)
set(_src ede-preferred-applications.cpp AppChoice.cpp)
ede_program(ede-preferred-applications SOURCES ${_src})
ede_translation_strings(${_src})

install(FILES ede-preferred-applications.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
