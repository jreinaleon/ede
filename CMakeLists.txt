# ede-shutdown: logout dialog; ends the labwc session (SIGTERM to labwc) or restarts and
# shuts down through logind
set(_src ede-shutdown.cpp Logout.cpp SystemPower.cpp)
set(_libs "")
if(TARGET ede_edelib_dbus)
  set(_libs ede_edelib_dbus)
endif()
ede_program(ede-shutdown SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})
