# services (mirrors services/Jamfile): the D-Bus service file is generated with the install prefix
set(prefix "${CMAKE_INSTALL_PREFIX}")
configure_file(org.equinoxproject.Launch.service.in ${CMAKE_CURRENT_BINARY_DIR}/org.equinoxproject.Launch.service @ONLY)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.equinoxproject.Launch.service DESTINATION ${DBUS_SERVICE_DIR})
