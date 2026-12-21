cmake_minimum_required(VERSION 3.20)
project(ede-desktop-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-desktop-conf (mirrors ede-desktop-conf/Jamfile)
set(_src ede-desktop-conf.cpp)
ede_program(ede-desktop-conf SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-desktop-conf DIR locale)

install(FILES ede-desktop-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
