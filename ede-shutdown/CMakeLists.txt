cmake_minimum_required(VERSION 3.20)
project(ede-shutdown VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-shutdown: logout dialog; ends the labwc session (SIGTERM to labwc) or restarts and
# shuts down through logind
set(_src ede-shutdown.cpp Logout.cpp SystemPower.cpp)
set(_libs "")
if(TARGET ede::edelib_dbus)
  set(_libs ede::edelib_dbus)
endif()
ede_program(ede-shutdown SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})

install(FILES ede-shutdown.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
