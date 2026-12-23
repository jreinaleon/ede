cmake_minimum_required(VERSION 3.20)
project(ede-applet-clipboard VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
ede_panel_applet(clipboard SOURCES Clipboard.cpp History.cpp)
target_compile_options(clipboard PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

# `ctest`: the list of cliphist, the menu texts and the running of programs.
include(CTest)
if(BUILD_TESTING)
  add_executable(history-test tests/history_test.cpp History.cpp)
  target_compile_options(history-test PRIVATE -Wall -Wextra -UNDEBUG)
  add_test(NAME history COMMAND history-test)
  set_tests_properties(history PROPERTIES TIMEOUT 60)
endif()
