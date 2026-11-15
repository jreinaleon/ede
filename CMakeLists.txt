# ede-help (mirrors ede-help/Jamfile): a script where @ededocdir@ is replaced with the doc directory
set(ededocdir "${CMAKE_INSTALL_PREFIX}/${EDE_DOC_DIR}")
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/ede-help.in _script)
string(REPLACE "@ededocdir@" "${ededocdir}" _script "${_script}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ede-help "${_script}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ede-help.in)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/ede-help DESTINATION ${EDE_BIN_DIR})
ede_manual(ede-help.txt)
