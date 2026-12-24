# Translations (mirrors po/Jamfile): every po/*.po is compiled with msgfmt and
# installed as <lang>/LC_MESSAGES/edelib.mo. Nothing is built if there are no .po files.
find_program(MSGFMT_EXECUTABLE msgfmt)
find_program(XGETTEXT_EXECUTABLE xgettext)

file(GLOB _po_files CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.po)
if(_po_files)
  if(MSGFMT_EXECUTABLE)
    set(_mo_files "")
    foreach(_po IN LISTS _po_files)
      get_filename_component(_lang ${_po} NAME_WE)
      set(_mo ${CMAKE_CURRENT_BINARY_DIR}/${_lang}.mo)
      add_custom_command(OUTPUT ${_mo}
        COMMAND ${MSGFMT_EXECUTABLE} ${_po} -o ${_mo}
        DEPENDS ${_po} VERBATIM)
      list(APPEND _mo_files ${_mo})
      install(FILES ${_mo} DESTINATION share/locale/${_lang}/LC_MESSAGES RENAME edelib.mo)
    endforeach()
    add_custom_target(translation ALL DEPENDS ${_mo_files})
  else()
    message(WARNING "msgfmt not found; .mo files will not be created")
  endif()
endif()

# Regenerates po/edelib.pot (same job as update-messages.sh); run it with: cmake --build . --target update-pot
if(XGETTEXT_EXECUTABLE)
  file(GLOB_RECURSE _pot_sources RELATIVE ${PROJECT_SOURCE_DIR} CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/edelib/*.h ${PROJECT_SOURCE_DIR}/edelib/*.c ${PROJECT_SOURCE_DIR}/edelib/*.cpp
    ${PROJECT_SOURCE_DIR}/src/*.h ${PROJECT_SOURCE_DIR}/src/*.c ${PROJECT_SOURCE_DIR}/src/*.cpp)
  # the descriptions of data/keys.sql (the last column of each row) are translated too
  add_custom_target(update-pot
    COMMAND sh -c "sed -n \"s/^    ('.*, '\\(.*\\)')[,\\;]$/_(\\\"\\1\\\")\\;/p\" data/keys.sql > po/keys-descriptions.c"
    COMMAND ${XGETTEXT_EXECUTABLE} -k_ -kN_ ${_pot_sources} tools/db/ede-db.cpp po/keys-descriptions.c -o po/edelib.pot
    COMMAND ${CMAKE_COMMAND} -E rm po/keys-descriptions.c
    WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
    COMMENT "Creating translation template" VERBATIM)
endif()
