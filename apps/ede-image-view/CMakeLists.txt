cmake_minimum_required(VERSION 3.20)
project(ede-image-view VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-image-view (mirrors ede-image-view/Jamfile)
set(_src ede-image-view.cpp)
ede_program(ede-image-view SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-image-view DIR locale)

install(FILES ede-image-view.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
