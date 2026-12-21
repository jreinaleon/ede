cmake_minimum_required(VERSION 3.20)
project(ede-polkit-agent VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(POLKIT_AGENT REQUIRED IMPORTED_TARGET polkit-agent-1)

# ede-polkit-agent: asks for the password when polkit needs one. Started by the session.
set(_src ede-polkit-agent.cpp)
ede_program(ede-polkit-agent SOURCES ${_src} LIBS PkgConfig::POLKIT_AGENT)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-polkit-agent DIR locale)
install(FILES ede-polkit-agent.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
