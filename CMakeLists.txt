cmake_minimum_required(VERSION 3.20)
project(ede-screensaver-conf VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-screensaver-conf: idle settings of the session (ede-idle.conf, used by ede-idle)
set(_src ede-screensaver-conf.cpp)
ede_program(ede-screensaver-conf SOURCES ${_src})
ede_translation_strings(${_src})

install(FILES ede-screensaver-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
