cmake_minimum_required(VERSION 3.20)
project(ede-notify-daemon VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

ede_require_layer_shell()
# ede-notify-daemon (mirrors ede-notify-daemon/Jamfile)
set(_src ede-notify-daemon.cpp NotifyWindow.cpp)
set(_libs "")
if(TARGET ede::edelib_dbus)
  set(_libs ede::edelib_dbus)
endif()
ede_program(ede-notify-daemon SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})
ede_manual(ede-notify-daemon.txt)
