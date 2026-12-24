cmake_minimum_required(VERSION 3.20)
project(ede-term-core VERSION 2.99.0 LANGUAGES C CXX)

# The terminal of EDE as a widget (edeterm::Terminal), used by ede-terminal and ede-ide. A static
# library over libvterm.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EDE_TERM_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET vterm>=0.3)

include(GNUInstallDirs)
add_library(ede_term STATIC core/Screen.cpp core/Pty.cpp core/Scheme.cpp ui/Settings.cpp ui/Terminal.cpp)
add_library(ede::term ALIAS ede_term)
set_target_properties(ede_term PROPERTIES EXPORT_NAME term)
target_include_directories(ede_term PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>"
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ui>"
  "$<INSTALL_INTERFACE:include/ede-term-core>")
target_link_libraries(ede_term PUBLIC ede::edelib_gui PkgConfig::VTERM util)
target_compile_options(ede_term PRIVATE -Wall -Wextra -Wno-missing-field-initializers)
target_compile_definitions(ede_term PRIVATE _GNU_SOURCE
  "EDE_TERM_LOCALE_DIR=\"${CMAKE_INSTALL_FULL_LOCALEDIR}\""
  "EDE_TERM_SCHEMES_DIR=\"${CMAKE_INSTALL_FULL_DATADIR}/ede/terminal/schemes\"")
if(EDE_TERM_SANITIZE)
  target_compile_options(ede_term PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(ede_term PUBLIC -fsanitize=address,undefined)
endif()

install(DIRECTORY schemes/ DESTINATION ${CMAKE_INSTALL_DATADIR}/ede/terminal/schemes
  FILES_MATCHING PATTERN "*.scheme")

ede_translation_strings(ui/Terminal.cpp)
ede_translations(DOMAIN ede-term-core DIR locale)

# ---------------------------------------------------------------- find_package(ede-term-core)
install(TARGETS ede_term EXPORT ede-term-core-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES core/Screen.h core/Pty.h core/Scheme.h ui/Settings.h ui/Terminal.h
  DESTINATION include/ede-term-core)
install(EXPORT ede-term-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-term-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-term-coreConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-term-coreConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-term-core)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-term-coreConfigVersion.cmake
  VERSION ${EDE_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-term-coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-term-coreConfigVersion.cmake
        DESTINATION lib/cmake/ede-term-core)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_screen tests/test_screen.cpp)
  target_link_libraries(test_screen PRIVATE ede::term)
  add_test(NAME screen COMMAND test_screen ${CMAKE_CURRENT_SOURCE_DIR}/schemes)
  set_tests_properties(screen PROPERTIES TIMEOUT 60)
endif()
