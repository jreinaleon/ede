# doc (mirrors doc/Jamfile). Manuals are only built when python is available (see ede_manual).
pkg_get_variable(_edelib_docdir edelib edelibdocdir)
set(EDELIB_API_INDEX "${_edelib_docdir}/html/index.html")
# index.txt.in only has @EDELIB_API_INDEX@; {edeversion} is an asciidoc attribute and stays untouched
configure_file(index.txt.in ${CMAKE_CURRENT_BINARY_DIR}/index.txt @ONLY)
ede_manual(${CMAKE_CURRENT_BINARY_DIR}/index.txt introduction.txt hacking.txt)
ede_manual(dbus-usage.txt TOC)

# Icons used by the generated HTML (iconsdir=images); they are installed together with the manuals
if(EDE_ASCIIDOC_COMMAND)
  add_custom_target(ede-manual-icons ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/manual/images ${PROJECT_BINARY_DIR}/doc/manual/images
    COMMENT "Copying the manual icons" VERBATIM)
  set_property(GLOBAL APPEND PROPERTY EDE_MANUAL_TARGETS ede-manual-icons)
endif()
