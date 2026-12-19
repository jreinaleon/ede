cmake_minimum_required(VERSION 3.20)
project(ede-applet-system-tray VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

ede_panel_applet(system_tray SOURCES Tray.cpp StatusNotifier.cpp LIBS ede::edelib_dbus)
