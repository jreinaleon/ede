# Checks of m4/pekwm.m4 for the bundled pekwm. The results feed cmake/config.h.cmake.in and pekwm/CMakeLists.txt.
include(CheckCSourceCompiles)
include(CheckCXXSourceCompiles)
include(CheckIncludeFileCXX)
include(CheckFunctionExists)
include(CheckLibraryExists)

set(PEKWM_LIBS X11 Xext)
set(PEKWM_CXXFLAGS_LIST "")
set(PEKWM_FEATURES "")
set(OPACITY 1)

check_function_exists(iconvctl HAVE_ICONVCTL)
check_function_exists(unsetenv HAVE_UNSETENV)
check_function_exists(swprintf HAVE_SWPRINTF)
check_c_source_compiles("#include <sys/time.h>
int main(void) { struct timeval *a = 0; timersub(a, a, a); return 0; }" HAVE_TIMERSUB)

# Xinerama
check_library_exists(Xinerama XineramaQueryScreens "" HAVE_XINERAMA)
if(HAVE_XINERAMA)
  list(APPEND PEKWM_LIBS Xinerama)
  string(APPEND PEKWM_FEATURES " Xinerama")
endif()

# Xft >= 2.0.0
pkg_check_modules(PEKWM_XFT xft>=2.0.0)
if(PEKWM_XFT_FOUND)
  set(HAVE_XFT 1)
  list(APPEND PEKWM_LIBS ${PEKWM_XFT_LDFLAGS})
  list(APPEND PEKWM_CXXFLAGS_LIST ${PEKWM_XFT_CFLAGS})
  string(APPEND PEKWM_FEATURES " Xft")
else()
  message(WARNING "Couldn't find Xft >= 2.0.0")
endif()

# XRandR >= 1.2.0
pkg_check_modules(PEKWM_XRANDR xrandr>=1.2.0)
if(PEKWM_XRANDR_FOUND)
  set(HAVE_XRANDR 1)
  list(APPEND PEKWM_LIBS ${PEKWM_XRANDR_LDFLAGS})
  list(APPEND PEKWM_CXXFLAGS_LIST ${PEKWM_XRANDR_CFLAGS})
  string(APPEND PEKWM_FEATURES " Xrandr")
else()
  message(WARNING "Couldn't find Xrandr >= 1.2.0")
endif()

# slist is a GNU extension: <slist> or <ext/slist>
check_include_file_cxx(limits HAVE_LIMITS)
check_include_file_cxx(slist HAVE_SLIST)
check_include_file_cxx(ext/slist HAVE_EXT_SLIST)
if(NOT HAVE_SLIST AND NOT HAVE_EXT_SLIST)
  message(FATAL_ERROR "Could not find slist or ext/slist include.")
endif()
if(HAVE_SLIST)
  check_cxx_source_compiles("#include <slist>
int main() { std::slist<int> t; return 0; }" SLIST_IN_STD)
endif()
if(SLIST_IN_STD)
  set(SLIST_NAMESPACE std)
else()
  check_cxx_source_compiles("#include <ext/slist>
int main() { __gnu_cxx::slist<int> t; return 0; }" SLIST_IN_GNU_CXX)
  if(SLIST_IN_GNU_CXX)
    set(SLIST_NAMESPACE __gnu_cxx)
  endif()
endif()

# Images
check_library_exists(Xpm XpmReadFileToPixmap "" HAVE_XPM_LIBRARY)
check_c_source_compiles("#include <X11/xpm.h>
int main(void) { int foo = XpmSuccess; return foo; }" HAVE_XPM_HEADER)
if(HAVE_XPM_LIBRARY AND HAVE_XPM_HEADER)
  set(HAVE_IMAGE_XPM 1)
  list(APPEND PEKWM_LIBS Xpm)
  string(APPEND PEKWM_FEATURES " image-xpm")
endif()

check_library_exists(jpeg jpeg_read_header "" HAVE_JPEG_LIBRARY)
check_c_source_compiles("#include <stdio.h>
#include <jpeglib.h>
int main(void) { return 0; }" HAVE_JPEGLIB_H)
if(HAVE_JPEG_LIBRARY AND HAVE_JPEGLIB_H)
  set(HAVE_IMAGE_JPEG 1)
  list(APPEND PEKWM_LIBS jpeg)
  string(APPEND PEKWM_FEATURES " image-jpeg")
endif()

pkg_check_modules(PEKWM_LIBPNG12 libpng12>=1.2.0)
if(PEKWM_LIBPNG12_FOUND)
  set(_png PEKWM_LIBPNG12)
else()
  pkg_check_modules(PEKWM_LIBPNG libpng>=1.0.0)
  set(_png PEKWM_LIBPNG)
endif()
if(${_png}_FOUND)
  set(HAVE_IMAGE_PNG 1)
  list(APPEND PEKWM_LIBS ${${_png}_LDFLAGS})
  list(APPEND PEKWM_CXXFLAGS_LIST ${${_png}_CFLAGS})
  string(APPEND PEKWM_FEATURES " image-png")
endif()

# Build info shown by pekwm --version
execute_process(COMMAND date OUTPUT_VARIABLE _built OUTPUT_STRIP_TRAILING_WHITESPACE)
set(FEATURES "${PEKWM_FEATURES}")
set(EXTRA_VERSION_INFO " Built on ${_built}")
