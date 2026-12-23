cmake_minimum_required(VERSION 3.20)
project(ede-removable-media VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

# ede-removable-media: mounts and ejects removable devices through udisks2. Started by the session.
set(_src ede-removable-media.cpp)
ede_program(ede-removable-media SOURCES ${_src} Udisks.cpp LIBS ede::edelib_dbus)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-removable-media DIR locale)

# the panel applet, with a gettext domain of its own
add_subdirectory(applet)

include(CTest)
if(BUILD_TESTING)
  find_program(EDE_DBUS_DAEMON dbus-daemon)
  # the test is a fake udisks2 written in Python: it needs dbus-python and PyGObject
  find_program(EDE_PYTHON_DBUS NAMES python3)
  if(EDE_PYTHON_DBUS)
    execute_process(COMMAND ${EDE_PYTHON_DBUS} -c "import dbus, gi" RESULT_VARIABLE _no_dbus ERROR_QUIET)
  endif()
  if(EDE_DBUS_DAEMON AND EDE_PYTHON_DBUS AND NOT _no_dbus)
    add_test(NAME udisks COMMAND ${EDE_PYTHON_DBUS} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.py
             $<TARGET_FILE:ede-removable-media>)
  endif()
endif()
