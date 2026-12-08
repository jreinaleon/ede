# ede-launch: runs programs, .desktop files and URLs with the preferred applications
set(_src ede-launch.cpp)
ede_program(ede-launch SOURCES ${_src})
ede_translation_strings(${_src})

# Default preferred applications, overridden by the user configuration
install(FILES ede-launch.conf DESTINATION ${EDE_CONFIG_DIR})
