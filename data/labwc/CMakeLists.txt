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
