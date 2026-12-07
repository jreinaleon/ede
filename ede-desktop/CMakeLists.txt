# ede-desktop (mirrors ede-desktop/Jamfile)
set(_src ede-desktop.cpp Wallpaper.cpp DesktopIcon.cpp MovableIcon.cpp Utils.cpp IconDialog.cpp Desktop.cpp)
set(_libs ${XSHAPE_LIBS})
if(TARGET ede_edelib_dbus)
  list(PREPEND _libs ede_edelib_dbus)
endif()
# USE_EDELIB_WINDOW is tested in Desktop.h, which several sources include, so it applies to all of them
ede_program(ede-desktop SOURCES ${_src} LIBS ${_libs} DEFINITIONS USE_EDELIB_WINDOW)

# Default desktop settings, overridden by the user configuration. The wallpaper path points to
# one of the wallpapers installed by data/wallpapers.
set(EDE_DEFAULT_WALLPAPER ${CMAKE_INSTALL_PREFIX}/${EDE_WALLPAPERS_DIR}/raindrops-1600x1200.jpg)
configure_file(ede-desktop.conf.in ${CMAKE_CURRENT_BINARY_DIR}/ede-desktop.conf @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-desktop.conf DESTINATION ${EDE_CONFIG_DIR})
