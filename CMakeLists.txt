cmake_minimum_required(VERSION 3.20)
project(EDE VERSION 2.1.1 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(PACKAGE_NAME "EDE")
set(PACKAGE_BUGREPORT "karijes@users.sourceforge.net")

option(EDE_ENABLE_DEBUG "Turn on debugging support" OFF)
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
execute_process(COMMAND ${FLTK_CONFIG} --ldstaticflags OUTPUT_VARIABLE _fl_ld_bare OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND ${FLTK_CONFIG} --use-images --ldstaticflags OUTPUT_VARIABLE _fl_ld OUTPUT_STRIP_TRAILING_WHITESPACE)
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
include(CheckCXXSourceCompiles)
include(CheckLibraryExists)

# FLTK with the layer-shell patch (fltk/patches): panel and desktop as layer surfaces
set(CMAKE_REQUIRED_FLAGS "${_fl_cxx}")
set(CMAKE_REQUIRED_LIBRARIES ${_fl_ld_bare_list})
check_cxx_source_compiles("#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/platform.H>
int main() { Fl_Window *w = 0; fl_wl_layer_window(w, FL_WL_LAYER_TOP, FL_WL_ANCHOR_BOTTOM, 0, FL_WL_KEYBOARD_NONE, 0); return fl_wl_layer_shell_available(); }" HAVE_FLTK_LAYER_SHELL)
unset(CMAKE_REQUIRED_FLAGS)
unset(CMAKE_REQUIRED_LIBRARIES)
if(NOT HAVE_FLTK_LAYER_SHELL)
  message(FATAL_ERROR "EDE needs FLTK with the layer-shell patch (fltk/patches); "
                      "tools/build-ede.sh builds it, or see tools/build-fltk.sh")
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

find_program(XGETTEXT_EXECUTABLE xgettext)

# pthread
find_package(Threads REQUIRED)
find_program(PYTHON_EXECUTABLE NAMES python python2)
find_program(ASCIIDOC_EXECUTABLE asciidoc)
# The manuals are built with the asciidoc.py shipped in doc/asciidoc, which is Python 2 code: it is used (as in
# Jam) when "python" is Python 2; otherwise the asciidoc of the system (the Python 3 version) is used if it exists.
set(EDE_ASCIIDOC_COMMAND "")
if(PYTHON_EXECUTABLE)
  execute_process(COMMAND ${PYTHON_EXECUTABLE} -c "import sys; print(sys.version_info[0])"
                  OUTPUT_VARIABLE _pyver OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
  if(_pyver EQUAL 2)
    set(EDE_ASCIIDOC_COMMAND ${PYTHON_EXECUTABLE} ${PROJECT_SOURCE_DIR}/doc/asciidoc/asciidoc.py)
  endif()
endif()
if(NOT EDE_ASCIIDOC_COMMAND AND ASCIIDOC_EXECUTABLE)
  set(EDE_ASCIIDOC_COMMAND ${ASCIIDOC_EXECUTABLE})
endif()
find_program(TIDY_EXECUTABLE tidy)
set(EDE_ASCIIDOC ${PROJECT_SOURCE_DIR}/doc/asciidoc/asciidoc.py)

configure_file(cmake/config.h.cmake.in ${PROJECT_BINARY_DIR}/config.h)

# ---------------------------------------------------------------- targets
include(cmake/EdeRules.cmake)
add_custom_target(potfile)

add_subdirectory(ede-about)
add_subdirectory(ede-appearance)
add_subdirectory(ede-autostart)
add_subdirectory(ede-conf)
add_subdirectory(ede-desktop-conf)
add_subdirectory(ede-dialog)
add_subdirectory(ede-image-view)
add_subdirectory(ede-preferred-applications)
add_subdirectory(ede-screensaver-conf)
add_subdirectory(ede-timedate)

add_subdirectory(ede-calc)
add_subdirectory(ede-desktop)
add_subdirectory(ede-help)
add_subdirectory(ede-keyboard-conf)
add_subdirectory(ede-launch)
add_subdirectory(ede-notify-daemon)
add_subdirectory(ede-screen-lock)
add_subdirectory(ede-tip)
add_subdirectory(ede-shutdown)
add_subdirectory(ede-panel)
add_subdirectory(ede-bug-tools)
add_subdirectory(doc)
add_subdirectory(tools)
add_subdirectory(data)
add_subdirectory(services)

# Manuals (only when python is available, as with Jam)
get_property(_manuals GLOBAL PROPERTY EDE_MANUAL_TARGETS)
if(_manuals)
  add_custom_target(doc ALL)
  add_dependencies(doc ${_manuals})
  install(DIRECTORY ${PROJECT_BINARY_DIR}/doc/manual DESTINATION ${EDE_DOC_DIR})
endif()

message(STATUS "EDE ${PROJECT_VERSION}: dbus=${EDELIB_DBUS_FOUND} layer-shell=${HAVE_FLTK_LAYER_SHELL}")
