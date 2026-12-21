cmake_minimum_required(VERSION 3.20)
project(ede-timedate VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-timedate (mirrors ede-timedate/Jamfile)
set(_src ede-timedate.cpp EDE_Calendar.cpp)
# changes are applied through systemd-timedated on D-Bus
set(_libs "")
if(TARGET ede::edelib_dbus)
  set(_libs ede::edelib_dbus)
endif()
ede_program(ede-timedate SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-timedate DIR locale)

install(FILES ede-timedate.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
