# FLTK and the optional edelib.

# FLTK through fltk-config, as EDE does (static libraries).
set(FLTK_CONFIG "" CACHE FILEPATH "Path to fltk-config (empty: search PATH)")
if(NOT FLTK_CONFIG)
  find_program(FLTK_CONFIG_FOUND fltk-config REQUIRED)
  set(FLTK_CONFIG "${FLTK_CONFIG_FOUND}")
endif()

execute_process(COMMAND "${FLTK_CONFIG}" --version
  OUTPUT_VARIABLE FLTK_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
if(FLTK_VERSION VERSION_LESS 1.4)
  message(FATAL_ERROR "FLTK 1.4 or newer is needed (found ${FLTK_VERSION})")
endif()

execute_process(COMMAND "${FLTK_CONFIG}" --use-images --cxxflags
  OUTPUT_VARIABLE _fltk_cxxflags OUTPUT_STRIP_TRAILING_WHITESPACE)
execute_process(COMMAND "${FLTK_CONFIG}" --use-images --ldstaticflags
  OUTPUT_VARIABLE _fltk_ldflags OUTPUT_STRIP_TRAILING_WHITESPACE)
separate_arguments(_fltk_cxxflags UNIX_COMMAND "${_fltk_cxxflags}")
separate_arguments(_fltk_ldflags UNIX_COMMAND "${_fltk_ldflags}")

# ede-glimmer runs as a native Wayland client when FLTK has its Wayland
# backend; XWayland is not to be relied on.
if(NOT _fltk_ldflags MATCHES "wayland")
  message(WARNING "This FLTK has no Wayland backend: ede-glimmer will only run "
                  "on X11. Build FLTK 1.4 with FLTK_BACKEND_WAYLAND=ON for Wayland.")
  set(EDE_GLIMMER_FLTK_WAYLAND 0)
else()
  set(EDE_GLIMMER_FLTK_WAYLAND 1)
endif()

add_library(glimmer_fltk INTERFACE)
target_compile_options(glimmer_fltk INTERFACE ${_fltk_cxxflags})
target_link_libraries(glimmer_fltk INTERFACE ${_fltk_ldflags})

# edelib: AUTO uses it when pkg-config finds it, ON requires it, OFF skips it.
set(EDE_GLIMMER_WITH_EDELIB AUTO CACHE STRING "Use edelib (AUTO, ON or OFF)")
set_property(CACHE EDE_GLIMMER_WITH_EDELIB PROPERTY STRINGS AUTO ON OFF)
set(EDELIB_PATH "" CACHE PATH "edelib install prefix (added to PKG_CONFIG_PATH)")

set(HAVE_EDELIB 0)
set(EDE_GLIMMER_EDELIB_STATUS "disabled")
if(NOT EDE_GLIMMER_WITH_EDELIB STREQUAL "OFF")
  if(EDELIB_PATH)
    set(ENV{PKG_CONFIG_PATH} "${EDELIB_PATH}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
    # Derive the prefix from the .pc location: edelib may have been
    # installed with cmake --install --prefix, which keeps the old prefix.
    set(PKG_CONFIG_ARGN "--define-prefix")
  endif()
  find_package(PkgConfig)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(EDELIB QUIET edelib)
  endif()
  if(EDELIB_FOUND)
    # No IMPORTED_TARGET: edelib's .pc files may carry include paths that
    # do not exist on this machine, which CMake rejects (same as EDE).
    add_library(glimmer_edelib INTERFACE)
    target_compile_options(glimmer_edelib INTERFACE ${EDELIB_CFLAGS})
    target_link_libraries(glimmer_edelib INTERFACE ${EDELIB_LDFLAGS})
    set(HAVE_EDELIB 1)
    set(EDE_GLIMMER_EDELIB_STATUS "${EDELIB_VERSION}")
  elseif(EDE_GLIMMER_WITH_EDELIB STREQUAL "ON")
    message(FATAL_ERROR "edelib not found; set EDELIB_PATH or use -DEDE_GLIMMER_WITH_EDELIB=OFF")
  else()
    set(EDE_GLIMMER_EDELIB_STATUS "not found")
  endif()
endif()

# PCRE2 (optional): much faster syntax highlighting than std::regex.
set(EDE_GLIMMER_WITH_PCRE2 AUTO CACHE STRING "Use PCRE2 for highlighting (AUTO, ON or OFF)")
set_property(CACHE EDE_GLIMMER_WITH_PCRE2 PROPERTY STRINGS AUTO ON OFF)
set(HAVE_PCRE2 0)
set(EDE_GLIMMER_REGEX_STATUS "std::regex")
if(NOT EDE_GLIMMER_WITH_PCRE2 STREQUAL "OFF")
  find_package(PkgConfig)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PCRE2 QUIET libpcre2-8)
  endif()
  if(PCRE2_FOUND)
    add_library(glimmer_pcre2 INTERFACE)
    target_compile_options(glimmer_pcre2 INTERFACE ${PCRE2_CFLAGS})
    target_link_libraries(glimmer_pcre2 INTERFACE ${PCRE2_LDFLAGS})
    set(HAVE_PCRE2 1)
    set(EDE_GLIMMER_REGEX_STATUS "PCRE2 ${PCRE2_VERSION}")
  elseif(EDE_GLIMMER_WITH_PCRE2 STREQUAL "ON")
    message(FATAL_ERROR "libpcre2-8 not found; install libpcre2-dev or use -DEDE_GLIMMER_WITH_PCRE2=OFF")
  endif()
endif()
