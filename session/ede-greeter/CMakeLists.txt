cmake_minimum_required(VERSION 3.20)
project(ede-greeter VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(nlohmann_json 3 REQUIRED)

# ede-greeter: graphical login for greetd. ede-login-conf configures it; ede-login-admin is the
# only part that runs as root (through pkexec).
# Where the greeter that greetd runs is installed. A build in a place that _greetd cannot read
# (a private home) sets it to the system one, so that saving the settings does not break the login.
set(EDE_GREETER_BINDIR "${CMAKE_INSTALL_PREFIX}/bin" CACHE PATH "bin directory of the installed greeter")
set(_common LoginConfig.cpp)
set(_greeter ede-greeter.cpp Greetd.cpp)
set(_defs "EDE_GREETER_BINDIR=\"${EDE_GREETER_BINDIR}\"" "EDE_BINDIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_BIN_DIR}\"")

ede_program(ede-greeter SOURCES ${_greeter} ${_common} LIBS nlohmann_json::nlohmann_json DEFINITIONS ${_defs})
ede_program(ede-login-conf SOURCES ede-login-conf.cpp ${_common} DEFINITIONS ${_defs})
ede_program(ede-login-admin SOURCES ede-login-admin.cpp ${_common} DEFINITIONS ${_defs})
ede_translation_strings(${_greeter} ede-login-conf.cpp ${_common})
ede_translations(DOMAIN ede-greeter DIR locale/greeter)
ede_translations(DOMAIN ede-login-conf DIR locale/conf)

configure_file(ede-greeter-session.in ${CMAKE_CURRENT_BINARY_DIR}/ede-greeter-session @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/ede-greeter-session DESTINATION ${EDE_BIN_DIR})
install(FILES ede-login-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
