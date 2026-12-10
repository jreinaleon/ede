cmake_minimum_required(VERSION 3.20)
project(ede-launch VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-launch: runs programs, .desktop files and URLs with the preferred applications
set(_src ede-launch.cpp)
ede_program(ede-launch SOURCES ${_src})
ede_translation_strings(${_src})

# Default preferred applications, overridden by the user configuration
install(FILES ede-launch.conf DESTINATION ${EDE_CONFIG_DIR})

install(FILES ede-launch.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

add_subdirectory(services)
