cmake_minimum_required(VERSION 3.20)
project(ede-data VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# data (mirrors data/Jamfile)
add_subdirectory(mime-types)
add_subdirectory(icon-themes)
add_subdirectory(wallpapers)
add_subdirectory(themes)
