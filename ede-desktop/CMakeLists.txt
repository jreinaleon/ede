# ede-desktop (mirrors ede-desktop/Jamfile)
set(_src ede-desktop.cpp Wallpaper.cpp DesktopIcon.cpp MovableIcon.cpp Utils.cpp IconDialog.cpp Desktop.cpp)
set(_libs ${XSHAPE_LIBS})
if(TARGET ede_edelib_dbus)
  list(PREPEND _libs ede_edelib_dbus)
endif()
# USE_EDELIB_WINDOW is tested in Desktop.h, which several sources include, so it applies to all of them
ede_program(ede-desktop SOURCES ${_src} LIBS ${_libs} DEFINITIONS USE_EDELIB_WINDOW)
