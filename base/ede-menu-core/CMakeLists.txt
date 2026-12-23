cmake_minimum_required(VERSION 3.20)
project(ede-menu-core VERSION 2.99.0 LANGUAGES C CXX)

# The reader of the XDG menu, for the start menu applet and the menu editor. A static library.
if(NOT TARGET ede::edelib_gui)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(ede_menu STATIC XdgMenuReader.cpp DesktopEntry.cpp MenuRules.cpp)
add_library(ede::menu ALIAS ede_menu)
set_target_properties(ede_menu PROPERTIES EXPORT_NAME menu POSITION_INDEPENDENT_CODE ON)
target_include_directories(ede_menu
  PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
         "$<INSTALL_INTERFACE:include/ede-menu-core>")
target_link_libraries(ede_menu PUBLIC ede::edelib_gui)
target_compile_definitions(ede_menu PRIVATE
  "EDE_MENU_LOCALE_DIR=\"${CMAKE_INSTALL_PREFIX}/share/locale\"")

include(GNUInstallDirs)
install(TARGETS ede_menu EXPORT ede-menu-core-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES XdgMenuReader.h DESTINATION include/ede-menu-core)
install(EXPORT ede-menu-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-menu-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-menu-coreConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-menu-coreConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-menu-core)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-menu-coreConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-menu-coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-menu-coreConfigVersion.cmake
        DESTINATION lib/cmake/ede-menu-core)

if(COMMAND ede_translations)
  ede_translation_strings(XdgMenuReader.cpp DesktopEntry.cpp)
  ede_translations(DOMAIN ede-menu-core DIR locale)
endif()

# dumps the menu with no interface (the test suite of the menu specification in tests/spec)
add_executable(menu_spec_dump EXCLUDE_FROM_ALL tests/menu_spec_dump.cpp)
target_link_libraries(menu_spec_dump PRIVATE ede_menu)
