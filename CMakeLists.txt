cmake_minimum_required(VERSION 3.20)
project(ede-autostart VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-autostart (mirrors ede-autostart/Jamfile)
ede_program(ede-autostart SOURCES ede-autostart.cpp)
