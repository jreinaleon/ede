cmake_minimum_required(VERSION 3.20)
project(ede-desktop VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.1 REQUIRED)
endif()

ede_require_layer_shell()
# ede-desktop: wallpaper and icons on a background layer surface
set(_src ede-desktop.cpp Wallpaper.cpp DesktopIcon.cpp Utils.cpp IconDialog.cpp IconPicker.cpp Desktop.cpp)
set(_libs "")
if(TARGET ede::edelib_dbus)
  list(PREPEND _libs ede::edelib_dbus)
endif()
# USE_EDELIB_WINDOW is tested in Desktop.h, which several sources include, so it applies to all of them
ede_program(ede-desktop SOURCES ${_src} LIBS ${_libs} DEFINITIONS USE_EDELIB_WINDOW)

# Default desktop settings, overridden by the user configuration. The wallpaper path points to
# one of the wallpapers installed by data/wallpapers.
set(EDE_DEFAULT_WALLPAPER ${CMAKE_INSTALL_PREFIX}/${EDE_WALLPAPERS_DIR}/raindrops-1600x1200.jpg)
configure_file(ede-desktop.conf.in ${CMAKE_CURRENT_BINARY_DIR}/ede-desktop.conf @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-desktop.conf DESTINATION ${EDE_CONFIG_DIR})

add_subdirectory(desktop-links)
