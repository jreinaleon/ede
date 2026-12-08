# ede-screen-lock and ede-idle: scripts installed as they are
install(PROGRAMS ede-screen-lock ede-idle DESTINATION ${EDE_BIN_DIR})
# default idle settings of the Wayland session (ede-idle)
install(FILES ede-idle.conf DESTINATION ${EDE_CONFIG_DIR})
