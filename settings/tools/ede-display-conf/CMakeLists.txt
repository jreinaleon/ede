cmake_minimum_required(VERSION 3.20)
project(ede-display-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-display-conf: resolution, position and scale of the screens (wlr-output-management)
set(_src ede-display-conf.cpp)
ede_program(ede-display-conf SOURCES ${_src})
ede_wayland_protocol(ede-display-conf protocols/wlr-output-management-unstable-v1.xml)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-display-conf DIR locale)

install(FILES ede-display-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
