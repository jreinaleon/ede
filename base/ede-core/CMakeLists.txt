cmake_minimum_required(VERSION 3.16)
# The series (x.y) is defined here and nowhere else; the third digit comes from git (cmake/EdeVersion.cmake).
project(edelib VERSION 2.99.0 LANGUAGES C CXX)
include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/EdeVersion.cmake)
ede_git_version()

option(EDELIB_ENABLE_RTTI "Definir EDELIB_HAVE_RTTI" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Tipo de compilacion" FORCE)
endif()
# without -DNDEBUG, same as the previous build system (Jam)
set(CMAKE_C_FLAGS_RELEASE "-O2")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

set(EDELIB_MAJOR_VERSION ${PROJECT_VERSION_MAJOR})
set(EDELIB_MINOR_VERSION ${PROJECT_VERSION_MINOR})
set(EDELIB_PATCH_VERSION ${PROJECT_VERSION_PATCH})
set(EDELIB_API_VERSION ${PROJECT_VERSION})

# ---------------------------------------------------------------- comprobaciones
include(CheckIncludeFile)
include(CheckSymbolExists)
include(CheckCSourceCompiles)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PUGIXML REQUIRED IMPORTED_TARGET pugixml)
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3>=3.37)  # STRICT tables

foreach(h inttypes.h memory.h pty.h stdint.h stdlib.h strings.h string.h sys/stat.h sys/types.h unistd.h libutil.h util.h libintl.h)
  string(TOUPPER "HAVE_${h}" v)
  string(REGEX REPLACE "[/.]" "_" v "${v}")
  check_include_file(${h} ${v})
endforeach()
set(USE_NLS ${HAVE_LIBINTL_H})

set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
check_symbol_exists(gmtime_r time.h HAVE_GMTIME_R)
check_symbol_exists(localtime_r time.h HAVE_LOCALTIME_R)
check_symbol_exists(stime time.h HAVE_STIME)
check_symbol_exists(grantpt stdlib.h HAVE_GRANTPT)
check_symbol_exists(ptsname stdlib.h HAVE_PTSNAME)
check_symbol_exists(unlockpt stdlib.h HAVE_UNLOCKPT)
check_symbol_exists(_getpty stdlib.h HAVE__GETPTY)
check_symbol_exists(setenv stdlib.h HAVE_SETENV)
check_symbol_exists(unsetenv stdlib.h HAVE_UNSETENV)
check_symbol_exists(daemon unistd.h HAVE_DAEMON)
check_symbol_exists(snprintf stdio.h HAVE_SNPRINTF)
check_symbol_exists(vsnprintf stdio.h HAVE_VSNPRINTF)
check_symbol_exists(mmap sys/mman.h HAVE_MMAP)
check_symbol_exists(inotify_init sys/inotify.h HAVE_INOTIFY)
unset(CMAKE_REQUIRED_DEFINITIONS)

check_c_source_compiles([=[
#include <stdio.h>
#define a(...) printf(__VA_ARGS__)
int main(void) { a("x"); return 0; }
]=] HAVE_ISO_VARARGS)
if(NOT HAVE_ISO_VARARGS)
  check_c_source_compiles([=[
#include <stdio.h>
#define a(args...) printf(args)
int main(void) { a("x"); return 0; }
]=] HAVE_GNUC_VARARGS)
endif()

# D-Bus: edelib has no D-Bus classes of its own; programs use sdbus-c++ (on sd-bus of libsystemd)
# and edelib_dbus only adds the header that drives its connection from the FLTK loop
pkg_check_modules(SDBUSCPP REQUIRED IMPORTED_TARGET sdbus-c++>=2.0)

find_program(FLTK_CONFIG fltk-config)
if(FLTK_CONFIG)
  execute_process(COMMAND ${FLTK_CONFIG} --cxxflags OUTPUT_VARIABLE _fl_cxx OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND ${FLTK_CONFIG} --use-images --ldflags OUTPUT_VARIABLE _fl_ld OUTPUT_STRIP_TRAILING_WHITESPACE)
  separate_arguments(FLTK_CXXFLAGS_LIST UNIX_COMMAND "${_fl_cxx}")
  separate_arguments(FLTK_LDFLAGS_LIST UNIX_COMMAND "${_fl_ld}")
  # FLTK is linked with -L/-l flags: let the tests and examples find it in the build tree
  get_filename_component(_fl_prefix ${FLTK_CONFIG} DIRECTORY)
  # the build tree goes first: the same folder may hold an older libedelib already installed,
  # and ede-db-build would load that one while ede-core is being built
  list(APPEND CMAKE_BUILD_RPATH ${PROJECT_BINARY_DIR} ${_fl_prefix}/../lib)
endif()

# ---------------------------------------------------------------- generated files
set(EDELIB_HAVE_ISO_VARARGS ${HAVE_ISO_VARARGS})
set(EDELIB_HAVE_GNUC_VARARGS ${HAVE_GNUC_VARARGS})
set(EDELIB_HAVE_RTTI ${EDELIB_ENABLE_RTTI})

configure_file(cmake/config.h.cmake.in ${PROJECT_BINARY_DIR}/config.h)
configure_file(cmake/edelib-config.h.cmake.in ${PROJECT_BINARY_DIR}/edelib/edelib-config.h)
# the schema of the configuration database is embedded from data/schema.sql
file(READ ${PROJECT_SOURCE_DIR}/data/schema.sql EDE_DB_SCHEMA)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/data/schema.sql)
configure_file(src/DbSchema.h.in ${PROJECT_BINARY_DIR}/DbSchema.h @ONLY)
configure_file(edelib/Version.h.in ${PROJECT_BINARY_DIR}/edelib/Version.h @ONLY)

# ---------------------------------------------------------------- bibliotecas
set(EDELIB_SOURCES
  src/Debug.c src/Config.cpp
  src/Db.cpp src/DesktopFile.cpp
  src/IconTheme.cpp src/LabwcSession.cpp src/CompositorSession.cpp src/MimeType.cpp src/Nls.cpp
  src/Resource.cpp src/Run.cpp
  src/StrUtil.cpp
  src/Util.cpp src/Xml.cpp
  src/xdgmime/xdgmime.c src/xdgmime/xdgmimealias.c src/xdgmime/xdgmimecache.c
  src/xdgmime/xdgmimeglob.c src/xdgmime/xdgmimeicon.c src/xdgmime/xdgmimeint.c
  src/xdgmime/xdgmimemagic.c src/xdgmime/xdgmimeparent.c)

set(EDELIB_GUI_SOURCES
  src/DirWatch.cpp src/Ede.cpp src/ExpandableGroup.cpp
  src/ForeignCallback.cpp
  src/IconLoader.cpp
  src/ToolBar.cpp
  src/MessageBox.cpp src/Rounded.cpp src/SingleInstance.cpp
  src/Window.cpp)

function(edelib_common_settings tgt)
  target_include_directories(${tgt} PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>
    $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}>
    $<BUILD_INTERFACE:${PROJECT_BINARY_DIR}/edelib>
    $<INSTALL_INTERFACE:include>)
  # shared, so the panel and its applets (and every program) share one copy of the singletons
  set_target_properties(${tgt} PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR})
  target_include_directories(${tgt} PRIVATE ${PROJECT_SOURCE_DIR}/src)
  target_compile_definitions(${tgt} PRIVATE HAVE_CONFIG_H USE_EDELIB_GETTEXT_DOMAIN "E_LOG_DOMAIN=\"edelib\"")
  target_compile_options(${tgt} PRIVATE -Wall)
  # Nls.cpp and MessageBox.cpp do not include config.h: without this, nls_support_init() did
  # not bind the text domains and _() did not translate in the library either
  if(USE_NLS)
    target_compile_definitions(${tgt} PRIVATE USE_NLS=1)
  endif()
endfunction()

add_library(edelib SHARED ${EDELIB_SOURCES})
target_compile_definitions(edelib PRIVATE EDE_PACKAGE_DB="${CMAKE_INSTALL_PREFIX}/share/ede/ede.db")
# pugixml is part of the API (Xml.h); the config file finds it again for the users
target_link_libraries(edelib PRIVATE PkgConfig::SQLITE3 PUBLIC $<BUILD_INTERFACE:PkgConfig::PUGIXML>)
edelib_common_settings(edelib)

if(FLTK_CONFIG)
  add_library(edelib_gui SHARED ${EDELIB_GUI_SOURCES})
  edelib_common_settings(edelib_gui)
  target_compile_options(edelib_gui PUBLIC $<BUILD_INTERFACE:${FLTK_CXXFLAGS_LIST}>)
  # FLTK is a shared library too; installed users get it from the ede::fltk target of the config file
  target_link_libraries(edelib_gui PUBLIC edelib $<BUILD_INTERFACE:${FLTK_LDFLAGS_LIST}>)

  # single_instance() raises the running instance with wlr-foreign-toplevel-management
  pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
  find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
  set(_ftl ${PROJECT_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)
  set(_gen ${PROJECT_BINARY_DIR}/protocols)
  add_custom_command(
    OUTPUT ${_gen}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h
           ${_gen}/wlr-foreign-toplevel-management-unstable-v1-protocol.c
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
    COMMAND ${WAYLAND_SCANNER} client-header ${_ftl} ${_gen}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${_ftl} ${_gen}/wlr-foreign-toplevel-management-unstable-v1-protocol.c
    DEPENDS ${_ftl})
  target_sources(edelib_gui PRIVATE ${_gen}/wlr-foreign-toplevel-management-unstable-v1-protocol.c
                                    ${_gen}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h)
  target_include_directories(edelib_gui PRIVATE ${_gen})
  target_link_libraries(edelib_gui PRIVATE PkgConfig::WAYLAND_CLIENT)

  # Rounded.cpp clears the corners of menus, popups and the panel
  pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)
  target_link_libraries(edelib_gui PRIVATE PkgConfig::CAIRO m)

  # header only (edelib/SdbusFltk.h): no library is built
  add_library(edelib_dbus INTERFACE)
  target_link_libraries(edelib_dbus INTERFACE edelib_gui $<BUILD_INTERFACE:PkgConfig::SDBUSCPP>)
endif()

# ---------------------------------------------------------------- tests
option(EDELIB_BUILD_TESTS "Compilar los tests" ON)
# the configuration database needs neither FLTK nor D-Bus: its tests run on their own
if(EDELIB_BUILD_TESTS)
  enable_testing()
  add_executable(run_db_tests ${PROJECT_SOURCE_DIR}/test/UnitTest.cpp ${PROJECT_SOURCE_DIR}/test/db.cpp
                              ${PROJECT_SOURCE_DIR}/test/run_tests.cpp)
  set_target_properties(run_db_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/test-db)
  target_compile_definitions(run_db_tests PRIVATE HAVE_CONFIG_H)
  target_compile_options(run_db_tests PRIVATE -Wall)
  target_link_libraries(run_db_tests PRIVATE edelib)
  add_test(NAME edelib-db COMMAND run_db_tests WORKING_DIRECTORY ${PROJECT_BINARY_DIR}/test-db)
endif()
if(EDELIB_BUILD_TESTS AND TARGET edelib_gui)
  enable_testing()

  # the tests use data files (and their own sources) with a relative path and write
  # temporary files: test/ is copied next to the executable and they run there.
  # If the data changes, cmake has to be run again to copy it.
  file(COPY ${PROJECT_SOURCE_DIR}/test/ DESTINATION ${PROJECT_BINARY_DIR}/test PATTERN "xdg" EXCLUDE)

  set(EDELIB_TEST_SOURCES
    UnitTest.cpp utest.cpp util.cpp strutil.cpp
    conf.cpp resource.cpp desktopfile.cpp string.cpp
    xml.cpp mime.cpp run.cpp
    labwc.cpp icontheme.cpp cursor.cpp imageops.cpp mimeapps.cpp run_tests.cpp)
  list(TRANSFORM EDELIB_TEST_SOURCES PREPEND ${PROJECT_SOURCE_DIR}/test/)

  add_executable(run_tests ${EDELIB_TEST_SOURCES})
  set_target_properties(run_tests PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/test)
  target_compile_definitions(run_tests PRIVATE HAVE_CONFIG_H)
  target_compile_options(run_tests PRIVATE -Wall ${FLTK_CXXFLAGS_LIST})
  target_link_libraries(run_tests PRIVATE edelib_gui)

  add_executable(icon-theme ${PROJECT_SOURCE_DIR}/test/xdg/icon-theme.cpp)
  set_target_properties(icon-theme PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/test/xdg)
  target_compile_options(icon-theme PRIVATE -Wall ${FLTK_CXXFLAGS_LIST})
  target_link_libraries(icon-theme PRIVATE edelib_gui)

  # Data files read by the tests; run_tests runs in the build test directory (see add_test below).
  foreach(_f ede.conf test.desktop test.xml test_configlongline.txt perf/asciidoc.html)
    configure_file(${PROJECT_SOURCE_DIR}/test/${_f} ${PROJECT_BINARY_DIR}/test/${_f} COPYONLY)
  endforeach()

  add_test(NAME edelib COMMAND run_tests WORKING_DIRECTORY ${PROJECT_BINARY_DIR}/test)

  # destroying a window (a dialog) must not take anything from the others; needs a display
  add_executable(window_test ${PROJECT_SOURCE_DIR}/test/window.cpp)
  target_compile_definitions(window_test PRIVATE HAVE_CONFIG_H)
  target_compile_options(window_test PRIVATE -Wall ${FLTK_CXXFLAGS_LIST})
  target_link_libraries(window_test PRIVATE edelib_gui)
  add_test(NAME edelib-window COMMAND window_test)
  set_tests_properties(edelib-window PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)

  # EDE_APPLICATION answers "--version" with the version ede_program() gives the program
  add_executable(version_arg ${PROJECT_SOURCE_DIR}/test/version_arg.cpp)
  set_target_properties(version_arg PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/test)
  target_compile_definitions(version_arg PRIVATE HAVE_CONFIG_H "EDE_PROGRAM_VERSION=\"9.8.7\"")
  target_compile_options(version_arg PRIVATE -Wall ${FLTK_CXXFLAGS_LIST})
  target_link_libraries(version_arg PRIVATE edelib_gui)
  add_test(NAME version-arg COMMAND version_arg --version)
  set_tests_properties(version-arg PROPERTIES PASS_REGULAR_EXPRESSION "version-test 9\\.8\\.7")
endif()

message(STATUS "edelib ${PROJECT_VERSION}: gui=${FLTK_CONFIG} sdbus-c++=${SDBUSCPP_VERSION}")

include(cmake/install-pc.cmake)
include(cmake/install-headers.cmake)

# Install the libraries (only the targets that were actually defined) and the ede-core CMake
# package: find_package(ede-core REQUIRED) gives ede::edelib, ede::edelib_gui, ede::edelib_dbus,
# ede::fltk and the common EDE rules (cmake/EdeCore.cmake) to every component repository.
set(_ede_core_targets "")
foreach(_t edelib edelib_gui edelib_dbus)
  if(TARGET ${_t})
    list(APPEND _ede_core_targets ${_t})
  endif()
endforeach()
install(TARGETS ${_ede_core_targets} EXPORT ede-core-targets
        LIBRARY DESTINATION lib ARCHIVE DESTINATION lib)
install(EXPORT ede-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-coreConfig.cmake.in
  ${PROJECT_BINARY_DIR}/ede-coreConfig.cmake INSTALL_DESTINATION lib/cmake/ede-core)
# An odd minor is a development series: there the components ask for no minimum version of ede-core.
math(EXPR EDE_SERIES_IS_DEVELOPMENT "${PROJECT_VERSION_MINOR} % 2")
configure_file(cmake/ede-coreConfigVersion.cmake.in ${PROJECT_BINARY_DIR}/ede-coreConfigVersion.cmake @ONLY)
install(FILES ${PROJECT_BINARY_DIR}/ede-coreConfig.cmake ${PROJECT_BINARY_DIR}/ede-coreConfigVersion.cmake
              cmake/EdeCore.cmake cmake/EdeVersion.cmake DESTINATION lib/cmake/ede-core)

# Install the color database and the top-level documentation files
install(FILES README INSTALL COPYING DESTINATION share/doc/edelib-${EDELIB_API_VERSION})

add_subdirectory(tools)

option(EDELIB_BUILD_EXAMPLES "Build the example programs" ON)
if(EDELIB_BUILD_EXAMPLES)
  add_subdirectory(examples)
endif()

add_subdirectory(po)

add_subdirectory(doc)
