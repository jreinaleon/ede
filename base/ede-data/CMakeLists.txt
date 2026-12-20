cmake_minimum_required(VERSION 3.20)
project(ede-data VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# data (mirrors data/Jamfile)
# ede-settings.conf: colors, fonts and icon theme of EDE programs (edelib Window)
file(GLOB _conf CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.conf)
if(_conf)
  install(FILES ${_conf} DESTINATION ${EDE_CONFIG_DIR})
endif()

add_subdirectory(mime-types)
add_subdirectory(icon-themes)
add_subdirectory(wallpapers)
add_subdirectory(themes)
