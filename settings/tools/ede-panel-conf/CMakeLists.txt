cmake_minimum_required(VERSION 3.20)
project(ede-panel-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core and panel SDK. Inside a bigger tree the rules are
# already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()

# ede-panel-conf: the settings of ede-panel
set(_src ede-panel-conf.cpp)
ede_program(ede-panel-conf SOURCES ${_src} LIBS dl)
target_include_directories(ede-panel-conf PRIVATE ${EDE_PANEL_SDK_INCLUDE_DIR})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-panel-conf DIR locale)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_panel_applets tests/test_applets.cpp)
  target_include_directories(test_panel_applets PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME panel-applets COMMAND test_panel_applets)
endif()

install(FILES ede-panel-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
