cmake_minimum_required(VERSION 3.20)
project(ede-applet-bluetooth VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()
if(NOT TARGET ede::bluez)
  find_package(ede-bluetooth-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
ede_panel_applet(bluetooth SOURCES Bluetooth.cpp LIBS ede::bluez)
target_compile_options(bluetooth PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
