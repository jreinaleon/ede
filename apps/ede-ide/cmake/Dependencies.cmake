# FLTK and edelib (only with ede-core). PCRE2 is looked for by ede-editor-core.

if(TARGET ede::fltk)
  # EDE's patched FLTK and edelib, from ede-core (EdeCore.cmake).
  add_library(glimmer_fltk INTERFACE)
  target_link_libraries(glimmer_fltk INTERFACE ede::fltk)
  # ede::fltk links FLTK with -L/-l flags, which give no build RPATH: without this the test
  # programs that do not link edelib do not find libfltk in the build tree.
  list(APPEND CMAKE_BUILD_RPATH "${EDE_CORE_PREFIX}/lib")
  execute_process(COMMAND "${EDE_FLTK_CONFIG}" --version
    OUTPUT_VARIABLE FLTK_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
  execute_process(COMMAND "${EDE_FLTK_CONFIG}" --use-images --ldflags
    OUTPUT_VARIABLE _fltk_ldflags OUTPUT_STRIP_TRAILING_WHITESPACE)

  add_library(glimmer_edelib INTERFACE)
  target_link_libraries(glimmer_edelib INTERFACE ede::edelib_gui)
  set(HAVE_EDELIB 1)

  # The terminal of the bottom panel (%term% commands).
  if(NOT TARGET ede::term)
    find_package(ede-term-core REQUIRED)
  endif()
  target_link_libraries(glimmer_edelib INTERFACE ede::term)
  set(HAVE_EDETERM 1)
  set(EDE_IDE_EDELIB_STATUS "ede-core ${EDE_CORE_VERSION}")
else()
  message(STATUS "ede-core not found: building ede-ide with plain CMake (FLTK only, no edelib)")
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
  separate_arguments(_fltk_cxxflags_list UNIX_COMMAND "${_fltk_cxxflags}")
  separate_arguments(_fltk_ldflags_list UNIX_COMMAND "${_fltk_ldflags}")

  add_library(glimmer_fltk INTERFACE)
  target_compile_options(glimmer_fltk INTERFACE ${_fltk_cxxflags_list})
  target_link_libraries(glimmer_fltk INTERFACE ${_fltk_ldflags_list})

  set(HAVE_EDELIB 0)
  set(HAVE_EDETERM 0)
  set(EDE_IDE_EDELIB_STATUS "no (plain CMake)")
endif()

# ede-ide runs as a native Wayland client when FLTK has its Wayland backend; XWayland is not
# to be relied on.
if(NOT _fltk_ldflags MATCHES "wayland")
  message(WARNING "This FLTK has no Wayland backend. Build FLTK 1.4 with "
                  "FLTK_BACKEND_WAYLAND=ON (EDE's ede-fltk does).")
  set(EDE_IDE_FLTK_WAYLAND 0)
else()
  set(EDE_IDE_FLTK_WAYLAND 1)
endif()
