cmake_minimum_required(VERSION 3.20)
project(ede-editor-core VERSION 2.99.0 LANGUAGES CXX)

# The base of EDE's text editors (ede-ide, epad, Writer): the document, the editor widget, the
# find bar, syntax highlighting and the text logic under them. A static library.
#
# It builds with EDE's rules (ede-core installed, or inside the EDE tree). ede-ide can also add
# this folder to a build against a plain FLTK 1.4: it then gives the glimmer_fltk target.
if(NOT TARGET glimmer_fltk AND NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(EDE_EDITOR_SANITIZE "Build with AddressSanitizer and UBSan" OFF)

# PCRE2 (optional): much faster syntax highlighting than std::regex.
set(EDE_EDITOR_WITH_PCRE2 AUTO CACHE STRING "Use PCRE2 for highlighting (AUTO, ON or OFF)")
set_property(CACHE EDE_EDITOR_WITH_PCRE2 PROPERTY STRINGS AUTO ON OFF)
set(HAVE_PCRE2 0)
if(NOT EDE_EDITOR_WITH_PCRE2 STREQUAL "OFF")
  find_package(PkgConfig)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PCRE2 QUIET IMPORTED_TARGET libpcre2-8)
  endif()
  if(PCRE2_FOUND)
    set(HAVE_PCRE2 1)
  elseif(EDE_EDITOR_WITH_PCRE2 STREQUAL "ON")
    message(FATAL_ERROR "libpcre2-8 not found; install libpcre2-dev or use -DEDE_EDITOR_WITH_PCRE2=OFF")
  endif()
endif()
configure_file(editor-config.h.in "${CMAKE_CURRENT_BINARY_DIR}/editor-config.h" @ONLY)

add_library(ede_editor STATIC
  core/FileText.cpp
  core/Highlighter.cpp
  core/Language.cpp
  core/Regex.cpp
  core/RegexConvert.cpp
  core/Search.cpp
  core/TextOps.cpp
  core/Xml.cpp
  ui/Ask.cpp
  ui/Document.cpp
  ui/EditorWidget.cpp
  ui/FindBar.cpp
  ui/SearchActions.cpp
  ui/Theme.cpp
)
# the whole window of an editor needs edelib: not in a build against a plain FLTK
if(TARGET ede::fltk)
  target_sources(ede_editor PRIVATE ui/PadWindow.cpp)
  target_link_libraries(ede_editor PUBLIC ede::edelib_gui)
endif()
add_library(ede::editor ALIAS ede_editor)
set_target_properties(ede_editor PROPERTIES EXPORT_NAME editor)
target_include_directories(ede_editor
  PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}"
  PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core>"
         "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/ui>"
         "$<INSTALL_INTERFACE:include/ede-editor-core>")
if(TARGET ede::fltk)
  target_link_libraries(ede_editor PUBLIC ede::fltk)
else()
  target_link_libraries(ede_editor PUBLIC glimmer_fltk)
endif()
if(HAVE_PCRE2)
  target_link_libraries(ede_editor PRIVATE PkgConfig::PCRE2)
endif()
target_compile_options(ede_editor PRIVATE -Wall -Wextra)
if(EDE_EDITOR_SANITIZE)
  target_compile_options(ede_editor PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(ede_editor PUBLIC -fsanitize=address,undefined)
endif()

include(GNUInstallDirs)
target_compile_definitions(ede_editor PRIVATE
  "EDE_EDITOR_LOCALE_DIR=\"${CMAKE_INSTALL_FULL_LOCALEDIR}\"")

# ---------------------------------------------------------------- translations (locale/*.po)
if(COMMAND ede_translations)
  ede_translation_strings(core/FileText.cpp core/Language.cpp core/Regex.cpp core/Search.cpp
                          core/Xml.cpp ui/Document.cpp ui/FindBar.cpp ui/PadWindow.cpp ui/SearchActions.cpp)
  ede_translations(DOMAIN ede-editor-core DIR locale)
endif()

# ---------------------------------------------------------------- find_package(ede-editor-core)
# Only with EDE's rules: a plain build of ede-ide links the library and installs nothing of it.
if(TARGET ede::fltk)
  install(TARGETS ede_editor EXPORT ede-editor-core-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(FILES
    core/FileText.h core/Highlighter.h core/Language.h core/Regex.h core/RegexConvert.h
    core/Search.h core/TextOps.h core/Xml.h
    ui/Ask.h ui/Document.h ui/EditorWidget.h ui/FindBar.h ui/PadWindow.h ui/SearchActions.h
    ui/Theme.h
    DESTINATION include/ede-editor-core)
  install(EXPORT ede-editor-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-editor-core)
  include(CMakePackageConfigHelpers)
  configure_package_config_file(cmake/ede-editor-coreConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ede-editor-coreConfig.cmake
    INSTALL_DESTINATION lib/cmake/ede-editor-core)
  write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-editor-coreConfigVersion.cmake
    VERSION ${EDE_VERSION} COMPATIBILITY SameMajorVersion)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-editor-coreConfig.cmake
                ${CMAKE_CURRENT_BINARY_DIR}/ede-editor-coreConfigVersion.cmake
          DESTINATION lib/cmake/ede-editor-core)
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
