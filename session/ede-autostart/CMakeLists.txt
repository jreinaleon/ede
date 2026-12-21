cmake_minimum_required(VERSION 3.20)
project(ede-autostart VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-autostart (mirrors ede-autostart/Jamfile)
ede_program(ede-autostart SOURCES ede-autostart.cpp)
ede_translation_strings(ede-autostart.cpp)
ede_translations(DOMAIN ede-autostart DIR locale)
