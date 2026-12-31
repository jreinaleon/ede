cmake_minimum_required(VERSION 3.20)
project(ede-screen-lock VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-output-power: turns outputs off and on (replaces wlopm in ede-idle)
add_executable(ede-output-power ede-output-power.c)
set_target_properties(ede-output-power PROPERTIES C_STANDARD 23)
target_compile_options(ede-output-power PRIVATE -Wall -Wextra)
target_compile_definitions(ede-output-power PRIVATE "EDE_PROGRAM_VERSION=\"${EDE_VERSION}\""
  "EDE_LOCALEDIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}/locale\"")
ede_translation_strings(ede-output-power.c)
ede_translations(DOMAIN ede-output-power DIR locale/output-power)
ede_wayland_protocol(ede-output-power protocols/wlr-output-power-management-unstable-v1.xml)
install(TARGETS ede-output-power RUNTIME DESTINATION ${EDE_BIN_DIR})

# messages of ede-idle (xgettext -L Shell -kt)
ede_translations(DOMAIN ede-idle DIR locale/idle)

# swaylock with translated words (ede-screen-lock prefers it)
ede_translations(DOMAIN ede-swaylock DIR locale/swaylock)
add_subdirectory(swaylock)

# ede-screen-lock and ede-idle: scripts installed as they are
install(PROGRAMS ede-screen-lock ede-idle DESTINATION ${EDE_BIN_DIR})
# default idle settings of the Wayland session (ede-idle)

install(FILES ede-screen-lock.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
