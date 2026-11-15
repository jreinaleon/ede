# evoke (mirrors evoke/Jamfile)
set(_src evoke.cpp EvokeService.cpp Splash.cpp Xsm.cpp Logout.cpp Xshutdown.cpp)
# Deliberately NOT defined: EDEWM_HAVE_NET_SPLASH. The Jamfile asks for it, but the evoke built by Jam
# never had it (its flags were lost), it changes the Splash class in Splash.h, and the code it enables
# needs FL_INTERNALS and FL/x.H to compile with current FLTK.
set_source_files_properties(evoke.cpp PROPERTIES COMPILE_DEFINITIONS USE_SIGHUP)
set(_libs "")
if(TARGET ede_edelib_dbus)
  set(_libs ede_edelib_dbus)
endif()
ede_program(evoke SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})
ede_manual(doc/evoke.txt TOC)

# ede-shutdown only needs Xlib and libm; it is installed like the other programs
ede_program(ede-shutdown KIND bare LIBS X11 m SOURCES ede-shutdown.cpp)

install(PROGRAMS ede-settings-apply DESTINATION ${EDE_BIN_DIR})
install(FILES ede-settings.conf ede-startup.conf DESTINATION ${EDE_CONFIG_DIR})
add_subdirectory(splash-themes)
