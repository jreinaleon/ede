# labwc configuration, replacing the former pekwm configuration
set(LABWC_CONFIG_DIR ${EDE_SYSCONF_DIR}/xdg/labwc)

configure_file(autostart.in ${CMAKE_CURRENT_BINARY_DIR}/autostart @ONLY)
install(FILES rc.xml menu.xml DESTINATION ${LABWC_CONFIG_DIR})
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/autostart DESTINATION ${LABWC_CONFIG_DIR})
