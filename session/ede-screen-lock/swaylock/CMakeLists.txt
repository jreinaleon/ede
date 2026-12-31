# ede-swaylock: swaylock 1.8.6 with its words translated (translate.patch). swaylock has no
# translations of its own, so it is built here; it keeps the PAM service and the
# configuration files of swaylock. Without its build dependencies, or without the sources,
# ede-screen-lock runs the system's swaylock (in English).
find_package(PkgConfig REQUIRED)
pkg_check_modules(SWAYLOCK IMPORTED_TARGET wayland-client xkbcommon cairo)
pkg_check_modules(SWAYLOCK_PROTOCOLS wayland-protocols>=1.25)
find_library(SWAYLOCK_PAM pam)
find_path(SWAYLOCK_PAM_INCLUDE security/pam_appl.h)
find_program(SWAYLOCK_GIT git)
if(NOT SWAYLOCK_FOUND OR NOT SWAYLOCK_PROTOCOLS_FOUND OR NOT SWAYLOCK_PAM OR NOT SWAYLOCK_PAM_INCLUDE
   OR NOT SWAYLOCK_GIT)
  message(WARNING "ede-swaylock is not built (needs git, libpam0g-dev, libcairo2-dev, "
    "libxkbcommon-dev and wayland-protocols): the screen lock stays in English")
  return()
endif()

include(FetchContent)
# pinned to the commit of the release: this program reads the password
FetchContent_Declare(swaylock
  GIT_REPOSITORY https://github.com/swaywm/swaylock
  GIT_TAG 44b82de635c3bc66b0093abd1cf8cc1c8b1b9c0f
  PATCH_COMMAND ${SWAYLOCK_GIT} apply ${CMAKE_CURRENT_SOURCE_DIR}/translate.patch
  UPDATE_DISCONNECTED TRUE
  # no CMakeLists.txt there: only fetch, never add_subdirectory
  SOURCE_SUBDIR none)
FetchContent_MakeAvailable(swaylock)

set(_config ${CMAKE_CURRENT_BINARY_DIR}/config)
file(CONFIGURE OUTPUT ${_config}/config.h CONTENT [[#pragma once
#define SYSCONFDIR "/etc"
#define SWAYLOCK_VERSION "@EDE_VERSION@"
#define HAVE_GDK_PIXBUF 0
]] @ONLY)

set(_src ${swaylock_SOURCE_DIR})
set(_sources background-image.c cairo.c comm.c log.c loop.c main.c pam.c password.c
  password-buffer.c pool-buffer.c render.c seat.c unicode.c)
list(TRANSFORM _sources PREPEND ${_src}/)
add_executable(ede-swaylock ${_sources})
set_target_properties(ede-swaylock PROPERTIES C_STANDARD 11)
target_compile_options(ede-swaylock PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-unused-result)
target_compile_definitions(ede-swaylock PRIVATE _POSIX_C_SOURCE=200809L
  "EDE_LOCALEDIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}/locale\"")
# BEFORE: the standalone build has a config.h of ede-core on its include path
target_include_directories(ede-swaylock BEFORE PRIVATE ${_config} ${_src}/include ${SWAYLOCK_PAM_INCLUDE})
target_link_libraries(ede-swaylock PRIVATE PkgConfig::SWAYLOCK ${SWAYLOCK_PAM} m rt)
pkg_get_variable(_protocols wayland-protocols pkgdatadir)
ede_wayland_protocol(ede-swaylock ${_protocols}/staging/ext-session-lock/ext-session-lock-v1.xml)
install(TARGETS ede-swaylock RUNTIME DESTINATION ${EDE_BIN_DIR})
