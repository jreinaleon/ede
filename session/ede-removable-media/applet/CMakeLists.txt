cmake_minimum_required(VERSION 3.20)
project(ede-applet-removable-media VERSION 2.99.0 LANGUAGES C CXX)

ede_panel_applet(removable_media SOURCES Media.cpp ../Udisks.cpp LIBS ede::edelib_dbus)
target_include_directories(removable_media PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
