# tools/l10n-prepare.sh: development helper that autotools generated inside tools/. It is generated in the build
# directory with absolute paths to the source tree, where the "potfile" target writes the messages.pot files.
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/l10n-prepare.sh.in _l10n)
string(REPLACE "@EDE_VERSION@" "${PROJECT_VERSION}" _l10n "${_l10n}")
string(REPLACE "\"../$i/locale/messages.pot\"" "\"${PROJECT_SOURCE_DIR}/$i/locale/messages.pot\"" _l10n "${_l10n}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/l10n-prepare.sh "${_l10n}")
file(CHMOD ${CMAKE_CURRENT_BINARY_DIR}/l10n-prepare.sh
     FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/l10n-prepare.sh.in)
