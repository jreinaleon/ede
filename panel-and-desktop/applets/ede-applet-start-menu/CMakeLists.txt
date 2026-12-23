cmake_minimum_required(VERSION 3.20)
project(ede-applet-start-menu VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

if(NOT TARGET ede::menu)
  find_package(ede-menu-core REQUIRED)
endif()

ede_panel_applet(start_menu SOURCES StartMenu.cpp LIBS ede::menu)

install(FILES menu/ede-applications.menu DESTINATION ${EDE_MENU_DIR})
file(GLOB _apps CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/menu/applications/*.desktop)
file(GLOB _dirs CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/menu/desktop-directories/*.directory)
install(FILES ${_apps} DESTINATION ${EDE_APPLICATIONS_DIR})
install(FILES ${_dirs} DESTINATION ${EDE_DATA_DIR}/desktop-directories)
