cmake_minimum_required(VERSION 3.20)
project(ede-applet-updates VERSION 2.99.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

ede_panel_applet(updates SOURCES Updates.cpp ../core/PackageKit.cpp LIBS ede::edelib_dbus)
target_include_directories(updates PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../core)
