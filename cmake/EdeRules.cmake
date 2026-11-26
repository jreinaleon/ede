# Helpers that replace the rules of build/*.jam

# ede_program(<name> [KIND edelib|edelib-bare|fltk|fltk-bare|bare] SOURCES <files>...
#             [LIBS <libs>...] [DEFINITIONS <defs>...] [NOINSTALL])
# Mirrors EdeProgram, EdeProgramAsFltkBare, FltkProgram, FltkProgramBare and ProgramBare.
function(ede_program name)
  cmake_parse_arguments(P "NOINSTALL" "KIND" "SOURCES;LIBS;DEFINITIONS" ${ARGN})
  if(NOT P_KIND)
    set(P_KIND edelib)
  endif()
  add_executable(${name} ${P_SOURCES})
  target_compile_definitions(${name} PRIVATE "E_LOG_DOMAIN=\"${name}\"" ${P_DEFINITIONS})
  set(_base "")
  if(P_KIND STREQUAL "edelib")
    set(_base ede_edelib_gui ede_fltk)
  elseif(P_KIND STREQUAL "edelib-bare")
    set(_base ede_edelib_gui_no_images ede_fltk_bare)
  elseif(P_KIND STREQUAL "fltk")
    set(_base ede_fltk)
  elseif(P_KIND STREQUAL "fltk-bare")
    set(_base ede_fltk_bare)
  endif()
  # Extra libraries go first so static libraries that depend on the base ones link correctly
  target_link_libraries(${name} PRIVATE ${P_LIBS} ${_base})
  if(NOT P_NOINSTALL)
    install(TARGETS ${name} RUNTIME DESTINATION ${EDE_BIN_DIR})
  endif()
endfunction()

# ede_translation_strings(<sources>...)
# Mirrors TranslationStrings: extracts strings to locale/messages.pot of the current directory.
# Unlike Jam it only runs with the "potfile" target, not with a normal build.
function(ede_translation_strings)
  if(NOT XGETTEXT_EXECUTABLE)
    return()
  endif()
  set(_srcs "")
  foreach(_s IN LISTS ARGN)
    file(RELATIVE_PATH _rel ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/${_s})
    list(APPEND _srcs ${_rel})
  endforeach()
  file(RELATIVE_PATH _dir ${PROJECT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
  string(REPLACE "/" "_" _tgt "potfile_${_dir}")
  add_custom_target(${_tgt}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_dir}/locale
    COMMAND ${XGETTEXT_EXECUTABLE} -k_ ${_srcs} -o ${_dir}/locale/messages.pot
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    COMMENT "Extracting strings for ${_dir}" VERBATIM)
  add_dependencies(potfile ${_tgt})
endfunction()

# INTERFACE targets built from the raw pkg-config flags, as Jam did. IMPORTED_TARGET would
# reject include directories that do not exist (e.g. -I/usr/include/cairo coming from fltk-config).
function(ede_pkg_target tgt prefix)
  add_library(${tgt} INTERFACE)
  target_compile_options(${tgt} INTERFACE ${${prefix}_CFLAGS})
  target_link_libraries(${tgt} INTERFACE ${${prefix}_LDFLAGS})
endfunction()

ede_pkg_target(ede_edelib EDELIB)
ede_pkg_target(ede_edelib_gui EDELIB_GUI)
ede_pkg_target(ede_edelib_gui_no_images EDELIB_GUI_NO_IMAGES)
if(EDELIB_DBUS_FOUND)
  ede_pkg_target(ede_edelib_dbus EDELIB_DBUS)
endif()
if(LIBSTARTUP_NOTIFICATION_FOUND)
  ede_pkg_target(ede_startup_notification LIBSTARTUP_NOTIFICATION)
endif()

# ede_manual(<file.txt>... [IMAGES <file>...] [TOC])
# Mirrors EdeManual/EdeManualWithToc: HTML is generated with the bundled asciidoc.py into
# <build>/doc/manual. The bundled asciidoc needs "python" (Python 2); without it nothing is built.
function(ede_manual)
  cmake_parse_arguments(M "TOC" "" "IMAGES" ${ARGN})
  if(NOT EDE_ASCIIDOC_COMMAND)
    return()
  endif()
  set(_outdir ${PROJECT_BINARY_DIR}/doc/manual)
  set(_toc "")
  if(M_TOC)
    set(_toc -a toc)
  endif()
  set(_cmd ${EDE_ASCIIDOC_COMMAND} ${_toc} -a icons -a iconsdir=images
           -a "edeversion=EDE ${PROJECT_VERSION}")
  set(_outputs "")
  foreach(_txt IN LISTS M_UNPARSED_ARGUMENTS)
    get_filename_component(_name ${_txt} NAME_WE)
    if(IS_ABSOLUTE ${_txt})
      set(_srcfile ${_txt})
    else()
      set(_srcfile ${CMAKE_CURRENT_SOURCE_DIR}/${_txt})
    endif()
    set(_out ${_outdir}/${_name}.html)
    if(TIDY_EXECUTABLE)
      add_custom_command(OUTPUT ${_out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${_outdir}
        COMMAND ${_cmd} -o ${_out}.tmp ${_srcfile}
        COMMAND /bin/sh -c "'${TIDY_EXECUTABLE}' -q -i '${_out}.tmp' > '${_out}'; rm -f '${_out}.tmp'"
        DEPENDS ${_srcfile} VERBATIM)
    else()
      add_custom_command(OUTPUT ${_out}
        COMMAND ${CMAKE_COMMAND} -E make_directory ${_outdir}
        COMMAND ${_cmd} -o ${_out} ${_srcfile}
        DEPENDS ${_srcfile} VERBATIM)
    endif()
    list(APPEND _outputs ${_out})
  endforeach()
  foreach(_img IN LISTS M_IMAGES)
    get_filename_component(_iname ${_img} NAME)
    add_custom_command(OUTPUT ${_outdir}/images/${_iname}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${_outdir}/images
      COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/${_img} ${_outdir}/images/${_iname}
      DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${_img} VERBATIM)
    list(APPEND _outputs ${_outdir}/images/${_iname})
  endforeach()
  # The output of a custom command can only be a dependency inside its own directory, so each call gets
  # its own target here and the top level "doc" target depends on these targets.
  list(GET M_UNPARSED_ARGUMENTS 0 _first)
  get_filename_component(_tname ${_first} NAME_WE)
  add_custom_target(manual-${_tname} DEPENDS ${_outputs})
  set_property(GLOBAL APPEND PROPERTY EDE_MANUAL_TARGETS manual-${_tname})
endfunction()

# ede_panel_applet(<name> SOURCES <files>... [LIBS <libs>...])
# Mirrors PanelApplet from ede-panel/Jamfile: <name>.so loaded by the panel, installed with mode 755.
function(ede_panel_applet name)
  cmake_parse_arguments(A "" "" "SOURCES;LIBS" ${ARGN})
  add_library(${name} MODULE ${A_SOURCES})
  set_target_properties(${name} PROPERTIES PREFIX "" SUFFIX ".so")
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/ede-panel)
  target_link_libraries(${name} PRIVATE ${A_LIBS} ede_edelib ede_edelib_gui ede_fltk)
  install(TARGETS ${name} LIBRARY DESTINATION ${EDE_PANEL_APPLETS_DIR}
          PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endfunction()
