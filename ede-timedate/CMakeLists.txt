# ede-timedate (mirrors ede-timedate/Jamfile)
set(_src ede-timedate.cpp EDE_Calendar.cpp)
# changes are applied through systemd-timedated on D-Bus
set(_libs "")
if(TARGET ede_edelib_dbus)
  set(_libs ede_edelib_dbus)
endif()
ede_program(ede-timedate SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})
