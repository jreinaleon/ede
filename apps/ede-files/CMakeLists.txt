cmake_minimum_required(VERSION 3.20)
project(ede-files VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# The program name is not decided yet (the repository was called efiler until 2026-12-18):
# the binary keeps the name of the original program.
set(EFILER_SOURCES
    efiler.cpp
    EDE_Browser.cpp
    EDE_DirTree.cpp
    EDE_FileDetailsView.cpp
    EDE_FileIconView.cpp
    Flu_Wrap_Group.cpp
    Fl_Icon_Browser.cxx
    OpenWith.cpp
    Properties.cpp
    Util.cpp
    ede_strverscmp.c
    fileops.cpp
    filesystem.cpp
    mailcap.cpp)

ede_program(efiler SOURCES ${EFILER_SOURCES})
ede_translation_strings(${EFILER_SOURCES})
