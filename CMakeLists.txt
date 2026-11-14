cmake_minimum_required(VERSION 3.20)
project(EDE VERSION 2.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PACKAGE_NAME "EDE")
set(PACKAGE_BUGREPORT "karijes@users.sourceforge.net")

option(EDE_ENABLE_DEBUG "Turn on debugging support" OFF)
option(EDE_ENABLE_SHAPE "Enable the XShape extension" ON)
set(EDELIB_PATH "" CACHE PATH "Alternative directory where edelib is installed")

# ---------------------------------------------------------------- install directories (relative to the prefix)
set(EDE_BIN_DIR           bin)
set(EDE_DATA_DIR          share)
set(EDE_SYSCONF_DIR       etc)
set(EDE_CONFIG_DIR        ${EDE_SYSCONF_DIR}/xdg/ede)
set(EDE_MENU_DIR          ${EDE_SYSCONF_DIR}/xdg/menus)
set(EDE_ICON_DIR          ${EDE_DATA_DIR}/icons)
set(EDE_MIME_DIR          ${EDE_DATA_DIR}/mime)
set(EDE_WALLPAPERS_DIR    ${EDE_DATA_DIR}/wallpapers)
set(EDE_DOC_DIR           ${EDE_DATA_DIR}/doc/ede-${PROJECT_VERSION})
set(EDE_THEMES_DIR        ${EDE_DATA_DIR}/ede/themes)
set(EDE_TIPS_DIR          ${EDE_DATA_DIR}/ede/tips)
set(EDE_PANEL_APPLETS_DIR ${EDE_DATA_DIR}/ede/panel-applets)
set(DBUS_SERVICE_DIR      ${EDE_DATA_DIR}/dbus-1/services)
set(XSESSIONS_DIR         ${EDE_DATA_DIR}/xsessions)
set(PEKWM_CONFIG_DIR      ${EDE_SYSCONF_DIR}/pekwm)
set(PEKWM_DATA_DIR        ${EDE_DATA_DIR}/pekwm)

# ---------------------------------------------------------------- compiler flags (as GLOBALFLAGS in Jamconfig)
add_compile_options(-Wall -Wno-long-long)
add_compile_definitions(HAVE_CONFIG_H)
if(EDE_ENABLE_DEBUG)
  add_compile_options(-g3)
  add_compile_definitions(_DEBUG DEBUG)
endif()
include_directories(${PROJECT_SOURCE_DIR} ${PROJECT_BINARY_DIR})

# ---------------------------------------------------------------- edelib
find_package(PkgConfig REQUIRED)
if(EDELIB_PATH)
  set(ENV{PKG_CONFIG_PATH} "${EDELIB_PATH}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
endif()
pkg_check_modules(EDELIB REQUIRED edelib)
pkg_check_modules(EDELIB_GUI REQUIRED edelib-gui)
pkg_check_modules(EDELIB_GUI_NO_IMAGES REQUIRED edelib-gui-no-images)
pkg_check_modules(EDELIB_DBUS edelib-dbus)
if(NOT EDELIB_DBUS_FOUND)
  message(STATUS "edelib is compiled without D-Bus, so EDE will be compiled without D-Bus support")
endif()

# ---------------------------------------------------------------- FLTK
find_program(FLTK_CONFIG fltk-config REQUIRED)
execute_process(COMMAND ${FLTK_CONFIG} --version OUTPUT_VARIABLE FLTK_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
if(FLTK_VERSION VERSION_LESS 1.1.7)
  message(FATAL_ERROR "FLTK ${FLTK_VERSION} found, but >= 1.1.7 is required")
endif()
execute_process(COMMAND ${FLTK_CONFIG} --cxxflags OUTPUT_VARIABLE _fl_cxx OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${FLTK_CONFIG} --ldflags OUTPUT_VARIABLE _fl_ld_bare OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${FLTK_CONFIG} --use-images --ldflags OUTPUT_VARIABLE _fl_ld OUTPUT_STRIP_TRAILING_WHITESPACE)
# same cleaning as configure.in: drop -Wno-non-virtual-dtor, -O1..-O3 and -lsupc++
string(REPLACE "-Wno-non-virtual-dtor" "" _fl_cxx "${_fl_cxx}")
string(REGEX REPLACE "-O[1-3]" "" _fl_cxx "${_fl_cxx}")
string(REPLACE "-lsupc++" "" _fl_ld_bare "${_fl_ld_bare}")
string(REPLACE "-lsupc++" "" _fl_ld "${_fl_ld}")
separate_arguments(_fl_cxx_list UNIX_COMMAND "${_fl_cxx}")
separate_arguments(_fl_ld_bare_list UNIX_COMMAND "${_fl_ld_bare}")
separate_arguments(_fl_ld_list UNIX_COMMAND "${_fl_ld}")

include(CheckFunctionExists)
include(CheckIncludeFile)
include(CheckCSourceCompiles)
include(CheckLibraryExists)

find_library(XPM_LIBRARY Xpm)
check_include_file(X11/xpm.h HAVE_X11_XPM_H)
if(XPM_LIBRARY AND HAVE_X11_XPM_H)
  set(HAVE_LIBXPM 1)
  list(APPEND _fl_ld_bare_list -lXpm)
  list(APPEND _fl_ld_list -lXpm)
endif()

add_library(ede_fltk_bare INTERFACE)
target_compile_options(ede_fltk_bare INTERFACE ${_fl_cxx_list})
target_link_libraries(ede_fltk_bare INTERFACE ${_fl_ld_bare_list})
add_library(ede_fltk INTERFACE)
target_compile_options(ede_fltk INTERFACE ${_fl_cxx_list})
target_link_libraries(ede_fltk INTERFACE ${_fl_ld_list})

# ---------------------------------------------------------------- system checks
set(CMAKE_REQUIRED_DEFINITIONS -D_GNU_SOURCE)
foreach(_f pselect setgroups asprintf setenv wcsncmp gettimeofday localtime_r gmtime_r strcasecmp)
  string(TOUPPER ${_f} _F)
  check_function_exists(${_f} HAVE_${_F})
endforeach()
unset(CMAKE_REQUIRED_DEFINITIONS)

check_c_source_compiles("#include <stdarg.h>
int main(void) { va_list l1, l2; l1 = l2; return 0; }" VA_LIST_IS_ASSIGNABLE)
if(NOT VA_LIST_IS_ASSIGNABLE)
  set(VA_LIST_IS_ARRAY 1)
endif()

if(EDE_ENABLE_SHAPE)
  check_include_file(X11/extensions/shape.h HAVE_X11_SHAPE_H)
  check_library_exists(Xext XShapeInputSelected "" HAVE_XEXT_SHAPE)
  if(HAVE_X11_SHAPE_H AND HAVE_XEXT_SHAPE)
    set(HAVE_SHAPE 1)
    set(XSHAPE_LIBS Xext)
  endif()
endif()

set(CMAKE_REQUIRED_LIBRARIES xkbfile X11)
check_c_source_compiles("#include <stdio.h>
#include <X11/XKBlib.h>
#include <X11/extensions/XKBrules.h>
int main(void) { FILE *fd = fopen(\"/some/file\", \"r\"); XkbRF_RulesPtr ptr = 0; XkbRF_LoadRules(fd, ptr); return 0; }" HAVE_XKBRULES)
unset(CMAKE_REQUIRED_LIBRARIES)
if(HAVE_XKBRULES)
  set(XKB_LIBS xkbfile)
endif()

pkg_check_modules(LIBSTARTUP_NOTIFICATION libstartup-notification-1.0)
if(LIBSTARTUP_NOTIFICATION_FOUND)
  set(HAVE_LIBSTARTUP_NOTIFICATION 1)
endif()

find_program(XGETTEXT_EXECUTABLE xgettext)

configure_file(cmake/config.h.cmake.in ${PROJECT_BINARY_DIR}/config.h)

# ---------------------------------------------------------------- targets
include(cmake/EdeRules.cmake)
add_custom_target(potfile)

add_subdirectory(ede-autostart)
add_subdirectory(ede-bell-conf)
add_subdirectory(ede-conf)
add_subdirectory(ede-desktop-conf)
add_subdirectory(ede-dialog)
add_subdirectory(ede-image-view)
add_subdirectory(ede-preferred-applications)
add_subdirectory(ede-screensaver-conf)
add_subdirectory(ede-timedate)

message(STATUS "EDE ${PROJECT_VERSION}: dbus=${EDELIB_DBUS_FOUND} shape=${HAVE_SHAPE} xkb=${HAVE_XKBRULES} startup-notification=${LIBSTARTUP_NOTIFICATION_FOUND} xpm=${HAVE_LIBXPM}")
