cmake_minimum_required(VERSION 3.20)
project(ede-keyring-prompt VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(PkgConfig REQUIRED)
# gcr speaks the D-Bus protocol of the prompter, secret exchange included
pkg_check_modules(GCR REQUIRED IMPORTED_TARGET gcr-4)

# ede-keyring-prompt: asks for the password of a keyring. Started by the session.
set(_src ede-keyring-prompt.cpp)
ede_program(ede-keyring-prompt SOURCES ${_src} LIBS PkgConfig::GCR)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-keyring-prompt DIR locale)
install(FILES ede-keyring-prompt.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
