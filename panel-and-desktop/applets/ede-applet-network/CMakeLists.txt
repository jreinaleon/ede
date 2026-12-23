cmake_minimum_required(VERSION 3.20)
project(ede-applet-network VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()
if(NOT TARGET ede::nmclient)
  find_package(ede-network-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
ede_panel_applet(network SOURCES Network.cpp LIBS ede::nmclient)
target_compile_options(network PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
