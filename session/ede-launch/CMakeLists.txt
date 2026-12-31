cmake_minimum_required(VERSION 3.20)
project(ede-launch VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-launch: runs programs, .desktop files and URLs with the preferred applications
set(_src ede-launch.cpp)
ede_program(ede-launch SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-launch DIR locale)

# $BROWSER of the EDE session: sensible-browser and xdg-open reach ede-launch through it
install(PROGRAMS ede-browser DESTINATION ${EDE_BIN_DIR})

# Default preferred applications, overridden by the user configuration

install(FILES ede-launch.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
# the default program of each file type (XDG_CURRENT_DESKTOP=EDE)
install(FILES ede-mimeapps.list DESTINATION ${EDE_APPLICATIONS_DIR})

add_subdirectory(services)
