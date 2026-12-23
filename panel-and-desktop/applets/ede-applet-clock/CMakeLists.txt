cmake_minimum_required(VERSION 3.20)
project(ede-applet-clock VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

ede_panel_applet(clock SOURCES Clock.cpp CalendarPopup.cpp)

include(CTest)
if(BUILD_TESTING)
  add_executable(month_grid_test tests/month_grid_test.cpp)
  target_include_directories(month_grid_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME clock-month-grid COMMAND month_grid_test)
endif()
