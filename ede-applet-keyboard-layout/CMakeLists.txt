cmake_minimum_required(VERSION 3.20)
project(ede-applet-keyboard-layout VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk 3.0 REQUIRED)
endif()

ede_panel_applet(keyboard_layout SOURCES KeyLayout.cpp)

file(GLOB _kbflags CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/kbflags/21x14/*.png)
install(FILES ${_kbflags} DESTINATION ${EDE_ICON_DIR}/kbflags/21x14)
