cmake_minimum_required(VERSION 3.20)
project(ede-help VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-help (mirrors ede-help/Jamfile): a script where @ededocdir@ is replaced with the doc directory
set(ededocdir "${CMAKE_INSTALL_PREFIX}/${EDE_DOC_DIR}")
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/ede-help.in _script)
string(REPLACE "@ededocdir@" "${ededocdir}" _script "${_script}")
string(REPLACE "@edelocaledir@" "${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}/locale" _script "${_script}")
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/ede-help "${_script}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/ede-help.in)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/ede-help DESTINATION ${EDE_BIN_DIR})
ede_manual(ede-help.txt)
# messages of the script (xgettext -L Shell -kt)
ede_translations(DOMAIN ede-help DIR locale)

install(FILES ede-help.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
