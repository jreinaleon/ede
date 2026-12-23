cmake_minimum_required(VERSION 3.20)
project(ede-updates VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# ede-updates: the window, and with --watch the background check started by the session
set(_src ede-updates.cpp watch.cpp)
ede_program(ede-updates SOURCES ${_src} core/PackageKit.cpp LIBS ede::edelib_dbus)
target_include_directories(ede-updates PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-updates DIR locale)
install(FILES ede-updates.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

# the panel applet, with a gettext domain of its own
add_subdirectory(applet)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_packagekit tests/test_packagekit.cpp core/PackageKit.cpp)
  target_include_directories(test_packagekit PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/core)
  target_link_libraries(test_packagekit PRIVATE ede::edelib_dbus)
  # the client and --watch against a fake PackageKit: it needs dbus-daemon, dbus-python and PyGObject
  find_program(EDE_DBUS_DAEMON dbus-daemon)
  find_program(EDE_PYTHON_DBUS NAMES python3)
  if(EDE_PYTHON_DBUS)
    execute_process(COMMAND ${EDE_PYTHON_DBUS} -c "import dbus, gi" RESULT_VARIABLE _no_dbus ERROR_QUIET)
  endif()
  if(EDE_DBUS_DAEMON AND EDE_PYTHON_DBUS AND NOT _no_dbus)
    add_test(NAME packagekit COMMAND ${EDE_PYTHON_DBUS} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.py
             $<TARGET_FILE:test_packagekit> $<TARGET_FILE:ede-updates>)
  endif()
endif()
