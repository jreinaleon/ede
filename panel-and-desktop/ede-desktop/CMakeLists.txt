cmake_minimum_required(VERSION 3.20)
project(ede-desktop VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

ede_require_layer_shell()
# ede-desktop: wallpaper and icons on a background layer surface
set(_src ede-desktop.cpp Wallpaper.cpp DesktopIcon.cpp Utils.cpp IconDialog.cpp IconPicker.cpp Desktop.cpp Trash.cpp)
set(_libs "")
if(TARGET ede::edelib_dbus)
  list(PREPEND _libs ede::edelib_dbus)
endif()
# USE_EDELIB_WINDOW is tested in Desktop.h, which several sources include, so it applies to all of them
ede_program(ede-desktop SOURCES ${_src} LIBS ${_libs} DEFINITIONS USE_EDELIB_WINDOW)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-desktop DIR locale)

add_subdirectory(desktop-links)
