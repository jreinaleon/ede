cmake_minimum_required(VERSION 3.20)
project(ede-applet-quick-launch VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk 3.0 REQUIRED)
endif()

ede_panel_applet(quick_launch SOURCES QuickLaunch.cpp)
