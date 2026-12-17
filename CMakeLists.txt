cmake_minimum_required(VERSION 3.20)
project(ede-session VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# labwc configuration, replacing the former pekwm configuration
set(LABWC_CONFIG_DIR ${EDE_SYSCONF_DIR}/xdg/labwc)

configure_file(autostart.in ${CMAKE_CURRENT_BINARY_DIR}/autostart @ONLY)
install(FILES rc.xml menu.xml DESTINATION ${LABWC_CONFIG_DIR})
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/autostart DESTINATION ${LABWC_CONFIG_DIR})

# labwc theme, selected by <theme><name>EDE</name> in rc.xml
install(FILES themerc DESTINATION share/themes/EDE/labwc)

# Session launcher: sets up the environment and starts labwc
configure_file(startede-labwc.in ${CMAKE_CURRENT_BINARY_DIR}/startede-labwc @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/startede-labwc DESTINATION bin)

# Session of the EDE compositor: launcher, the programs it starts and the entry for display managers
configure_file(startede-compositor.in ${CMAKE_CURRENT_BINARY_DIR}/startede-compositor @ONLY)
configure_file(ede-session-autostart.in ${CMAKE_CURRENT_BINARY_DIR}/ede-session-autostart @ONLY)
configure_file(ede.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/ede.desktop @ONLY)
configure_file(ede-labwc.desktop.in ${CMAKE_CURRENT_BINARY_DIR}/ede-labwc.desktop @ONLY)
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/startede-compositor
                 ${CMAKE_CURRENT_BINARY_DIR}/ede-session-autostart DESTINATION bin)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede.desktop ${CMAKE_CURRENT_BINARY_DIR}/ede-labwc.desktop
        DESTINATION share/wayland-sessions)
