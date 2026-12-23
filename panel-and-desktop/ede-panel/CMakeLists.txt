cmake_minimum_required(VERSION 3.20)
project(ede-panel VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

ede_require_layer_shell()

ede_program(ede-panel SOURCES DropDown.cpp Hider.cpp Panel.cpp AppletManager.cpp ede-panel.cpp LIBS dl)
ede_translation_strings(DropDown.cpp Hider.cpp Panel.cpp AppletManager.cpp ede-panel.cpp)
ede_translations(DOMAIN ede-panel DIR locale)

# ---------------------------------------------------------------- applet SDK
# Applets are separate repositories: they get Applet.h, AppletHover.h and ede_panel_applet()
# from find_package(ede-panel-sdk). In a bigger tree they use these sources directly.
set(EDE_PANEL_SDK_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR} PARENT_SCOPE)
set(EDE_PANEL_SDK_INCLUDE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/EdePanelSdk.cmake)

set(EDE_PANEL_SDK_INCLUDE include/ede-panel)
install(FILES Applet.h AppletHover.h DESTINATION ${EDE_PANEL_SDK_INCLUDE})
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-panel-sdkConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-panel-sdkConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-panel-sdk PATH_VARS EDE_PANEL_SDK_INCLUDE)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-panel-sdkConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-panel-sdkConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-panel-sdkConfigVersion.cmake
              cmake/EdePanelSdk.cmake
        DESTINATION lib/cmake/ede-panel-sdk)
