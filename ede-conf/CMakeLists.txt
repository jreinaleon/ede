cmake_minimum_required(VERSION 3.20)
project(ede-conf VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-conf (mirrors ede-conf/Jamfile)
set(_src ede-conf.cpp)
ede_program(ede-conf SOURCES ${_src})
ede_translation_strings(${_src})
install(FILES ede-conf.conf DESTINATION ${EDE_CONFIG_DIR})

install(FILES ede-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
