cmake_minimum_required(VERSION 3.20)
project(ede-screen-lock VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-screen-lock and ede-idle: scripts installed as they are
install(PROGRAMS ede-screen-lock ede-idle DESTINATION ${EDE_BIN_DIR})
# default idle settings of the Wayland session (ede-idle)
install(FILES ede-idle.conf DESTINATION ${EDE_CONFIG_DIR})

install(FILES ede-screen-lock.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
