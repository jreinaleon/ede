# ede-compositor: the EDE Wayland compositor, on top of wlroots. GPL-2+.
cmake_minimum_required(VERSION 3.25)
# The series (x.y) is shared by all the EDE components; the third digit stays 0 here: this
# component does not use ede-core, which is where it is computed from git.
project(ede-compositor VERSION 2.99.0 LANGUAGES C)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(EDE_WERROR "Treat warnings as errors (CI)" OFF)
option(EDE_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(EDE_ANALYZER "Run gcc -fanalyzer while compiling (GCC only)" OFF)

include(CheckCompilerFlag)
include(CheckLinkerFlag)
include(GNUInstallDirs)

find_package(PkgConfig REQUIRED)
# IMPORTED_TARGET makes the include directories SYSTEM, so the warnings and
# clang-tidy do not look at the headers of the dependencies.
pkg_check_modules(WLROOTS REQUIRED IMPORTED_TARGET wlroots-0.20)
pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
pkg_check_modules(XKBCOMMON REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(PIXMAN REQUIRED IMPORTED_TARGET pixman-1)
pkg_check_modules(FCFT REQUIRED IMPORTED_TARGET fcft)
pkg_check_modules(LIBINPUT REQUIRED IMPORTED_TARGET libinput)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd) # sd-bus, for a11y_bus.c

# wlroots does not ship the header of wlr-layer-shell: it is made from the protocol XML
# (wlr-protocols, MIT; copied in protocols/).
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
set(ede_proto_dir ${CMAKE_CURRENT_BINARY_DIR}/protocols)
set(ede_layer_xml ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml)
add_custom_command(
  OUTPUT ${ede_proto_dir}/wlr-layer-shell-unstable-v1-protocol.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ede_proto_dir}
  COMMAND ${WAYLAND_SCANNER} server-header ${ede_layer_xml} ${ede_proto_dir}/wlr-layer-shell-unstable-v1-protocol.h
  DEPENDS ${ede_layer_xml})
# wlr-output-power-management: wlroots includes the generated header in its own, so we make it.
set(ede_power_xml ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-output-power-management-unstable-v1.xml)
add_custom_command(
  OUTPUT ${ede_proto_dir}/wlr-output-power-management-unstable-v1-protocol.h
  COMMAND ${CMAKE_COMMAND} -E make_directory ${ede_proto_dir}
  COMMAND ${WAYLAND_SCANNER} server-header ${ede_power_xml} ${ede_proto_dir}/wlr-output-power-management-unstable-v1-protocol.h
  DEPENDS ${ede_power_xml})
add_custom_target(ede_protocols DEPENDS ${ede_proto_dir}/wlr-layer-shell-unstable-v1-protocol.h
  ${ede_proto_dir}/wlr-output-power-management-unstable-v1-protocol.h)

# --- Section 5.1 of docs/08-compositor.md (ede repository): security measures ---

set(ede_warnings
  -Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Wstrict-prototypes)
if(EDE_WERROR)
  list(APPEND ede_warnings -Werror)
endif()

set(ede_hardening
  -fstack-protector-strong
  -fstack-clash-protection
  -ftrivial-auto-var-init=zero)
# Fortify needs optimization; Debug builds (-O0) would only get a warning.
set(ede_fortify "$<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE;-D_FORTIFY_SOURCE=3>")

if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  list(APPEND ede_hardening -fcf-protection=full)
endif()

set(ede_link -pie -Wl,-z,relro,-z,now,-z,noexecstack)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$")
  # The glibc start files on Debian carry no CET property, so without these
  # the executable is not marked IBT/SHSTK even when compiled with CET.
  check_linker_flag(C "LINKER:-z,ibt" ede_has_ibt)
  check_linker_flag(C "LINKER:-z,shstk" ede_has_shstk)
  if(ede_has_ibt AND ede_has_shstk)
    list(APPEND ede_link -Wl,-z,ibt,-z,shstk)
  endif()
endif()

set(ede_sanitize)
if(EDE_SANITIZE)
  set(ede_sanitize -fsanitize=address,undefined -fno-sanitize-recover=undefined
                   -fno-omit-frame-pointer)
endif()

set(ede_analyzer)
if(EDE_ANALYZER)
  check_compiler_flag(C -fanalyzer ede_has_analyzer)
  if(NOT ede_has_analyzer)
    message(FATAL_ERROR "EDE_ANALYZER needs a compiler with -fanalyzer (GCC)")
  endif()
  set(ede_analyzer -fanalyzer)
endif()

add_executable(ede-compositor
  src/main.c
  src/config.c
  src/ipc.c
  src/ipc_parse.c
  src/spawn.c
  src/layer.c
  src/output.c
  src/view.c
  src/foreign.c
  src/workspace.c
  src/decor.c
  src/protocols.c
  src/idle.c
  src/pointer.c
  src/lock.c
  src/input.c
  src/a11y.c
  src/a11y_bus.c
  src/magnifier.c)
add_dependencies(ede-compositor ede_protocols)
target_include_directories(ede-compositor SYSTEM PRIVATE ${ede_proto_dir})
target_compile_definitions(ede-compositor PRIVATE WLR_USE_UNSTABLE _GNU_SOURCE
  "EDE_PROGRAM_VERSION=\"${PROJECT_VERSION}\"")
target_compile_options(ede-compositor PRIVATE
  ${ede_warnings} ${ede_hardening} ${ede_fortify} ${ede_sanitize} ${ede_analyzer})
target_link_options(ede-compositor PRIVATE ${ede_link} ${ede_sanitize})
target_link_libraries(ede-compositor PRIVATE PkgConfig::WLROOTS PkgConfig::WAYLAND_SERVER
  PkgConfig::XKBCOMMON PkgConfig::PIXMAN PkgConfig::FCFT PkgConfig::LIBINPUT PkgConfig::SYSTEMD
  m) # sqrtf, for the round corners of the frames

install(TARGETS ede-compositor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# --- Tests ---
enable_testing()
# The IPC parser (no wlroots): unit tests and a fuzz smoke test, also under ASan/UBSan.
add_executable(ipc-parse-test tests/ipc_parse_test.c tests/fuzz_ipc.c src/ipc_parse.c)
target_compile_options(ipc-parse-test PRIVATE
  ${ede_warnings} ${ede_hardening} ${ede_fortify} ${ede_sanitize} ${ede_analyzer})
target_link_options(ipc-parse-test PRIVATE ${ede_link} ${ede_sanitize})
add_test(NAME ipc-parse COMMAND ipc-parse-test)
# --version answers before anything is started
add_test(NAME version COMMAND ede-compositor --version)
set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "ede-compositor [0-9]+\\.[0-9]+\\.[0-9]+")

# libFuzzer target of the same code (needs clang with the fuzzer runtime): cmake -DEDE_FUZZ=ON
option(EDE_FUZZ "Build the libFuzzer target of the IPC parser (clang)" OFF)
if(EDE_FUZZ)
  add_executable(fuzz-ipc tests/fuzz_ipc.c src/ipc_parse.c)
  target_compile_definitions(fuzz-ipc PRIVATE EDE_LIBFUZZER)
  target_compile_options(fuzz-ipc PRIVATE ${ede_warnings} -fsanitize=fuzzer,address,undefined)
  target_link_options(fuzz-ipc PRIVATE -fsanitize=fuzzer,address,undefined)
endif()
# Backend, renderer, allocator and scene come up and go down (headless).
add_test(NAME init-only COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/init-only.sh $<TARGET_FILE:ede-compositor>)

# Headless: a real client (foot) is mapped and drawn, screenshot with grim.
add_test(NAME headless-foot COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/headless.sh $<TARGET_FILE:ede-compositor>)
set_tests_properties(headless-foot PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)

# Test client for wlr-layer-shell (needs wayland-client and wayland-protocols).
pkg_check_modules(WAYLAND_CLIENT IMPORTED_TARGET wayland-client)
pkg_get_variable(ede_wayland_protocols wayland-protocols pkgdatadir)
if(WAYLAND_CLIENT_FOUND AND ede_wayland_protocols)
  set(ede_xdg_xml ${ede_wayland_protocols}/stable/xdg-shell/xdg-shell.xml)
  set(ede_client_gen ${ede_proto_dir}/wlr-layer-shell-unstable-v1-client-protocol.h
    ${ede_proto_dir}/wlr-layer-shell-unstable-v1-protocol-client.c
    ${ede_proto_dir}/xdg-shell-client-protocol.h ${ede_proto_dir}/xdg-shell-protocol-client.c
    ${ede_proto_dir}/xdg-decoration-unstable-v1-client-protocol.h
    ${ede_proto_dir}/xdg-decoration-unstable-v1-protocol-client.c
    ${ede_proto_dir}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h
    ${ede_proto_dir}/wlr-foreign-toplevel-management-unstable-v1-protocol-client.c
    ${ede_proto_dir}/ext-workspace-v1-client-protocol.h ${ede_proto_dir}/ext-workspace-v1-protocol-client.c
    ${ede_proto_dir}/primary-selection-unstable-v1-client-protocol.h
    ${ede_proto_dir}/primary-selection-unstable-v1-protocol-client.c
    ${ede_proto_dir}/ext-session-lock-v1-client-protocol.h ${ede_proto_dir}/ext-session-lock-v1-protocol-client.c
    ${ede_proto_dir}/ext-idle-notify-v1-client-protocol.h ${ede_proto_dir}/ext-idle-notify-v1-protocol-client.c
    ${ede_proto_dir}/fractional-scale-v1-client-protocol.h ${ede_proto_dir}/fractional-scale-v1-protocol-client.c
    ${ede_proto_dir}/idle-inhibit-unstable-v1-client-protocol.h ${ede_proto_dir}/idle-inhibit-unstable-v1-protocol-client.c
    ${ede_proto_dir}/xdg-dialog-v1-client-protocol.h ${ede_proto_dir}/xdg-dialog-v1-protocol-client.c
    ${ede_proto_dir}/wlr-output-power-management-unstable-v1-client-protocol.h
    ${ede_proto_dir}/wlr-output-power-management-unstable-v1-protocol-client.c)
  set(ede_session_xmls
    ${ede_wayland_protocols}/staging/ext-session-lock/ext-session-lock-v1.xml
    ${ede_wayland_protocols}/staging/ext-idle-notify/ext-idle-notify-v1.xml
    ${ede_wayland_protocols}/staging/fractional-scale/fractional-scale-v1.xml
    ${ede_wayland_protocols}/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml
    ${ede_wayland_protocols}/staging/xdg-dialog/xdg-dialog-v1.xml
    ${ede_power_xml})
  set(ede_session_gen_cmds)
  foreach(xml IN LISTS ede_session_xmls)
    get_filename_component(xml_name ${xml} NAME_WE)
    list(APPEND ede_session_gen_cmds
      COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${ede_proto_dir}/${xml_name}-client-protocol.h
      COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${ede_proto_dir}/${xml_name}-protocol-client.c)
  endforeach()
  set(ede_primary_xml ${ede_wayland_protocols}/unstable/primary-selection/primary-selection-unstable-v1.xml)
  set(ede_decoration_xml ${ede_wayland_protocols}/unstable/xdg-decoration/xdg-decoration-unstable-v1.xml)
  set(ede_foreign_xml ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)
  set(ede_workspace_xml ${ede_wayland_protocols}/staging/ext-workspace/ext-workspace-v1.xml)
  add_custom_command(OUTPUT ${ede_client_gen}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${ede_proto_dir}
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_layer_xml} ${ede_proto_dir}/wlr-layer-shell-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_layer_xml} ${ede_proto_dir}/wlr-layer-shell-unstable-v1-protocol-client.c
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_xdg_xml} ${ede_proto_dir}/xdg-shell-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_xdg_xml} ${ede_proto_dir}/xdg-shell-protocol-client.c
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_decoration_xml} ${ede_proto_dir}/xdg-decoration-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_decoration_xml} ${ede_proto_dir}/xdg-decoration-unstable-v1-protocol-client.c
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_foreign_xml} ${ede_proto_dir}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_foreign_xml} ${ede_proto_dir}/wlr-foreign-toplevel-management-unstable-v1-protocol-client.c
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_workspace_xml} ${ede_proto_dir}/ext-workspace-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_workspace_xml} ${ede_proto_dir}/ext-workspace-v1-protocol-client.c
    COMMAND ${WAYLAND_SCANNER} client-header ${ede_primary_xml} ${ede_proto_dir}/primary-selection-unstable-v1-client-protocol.h
    COMMAND ${WAYLAND_SCANNER} private-code ${ede_primary_xml} ${ede_proto_dir}/primary-selection-unstable-v1-protocol-client.c
    ${ede_session_gen_cmds}
    DEPENDS ${ede_layer_xml} ${ede_xdg_xml} ${ede_decoration_xml} ${ede_foreign_xml} ${ede_workspace_xml}
      ${ede_primary_xml} ${ede_session_xmls})
  add_executable(layer-client tests/layer_client.c ${ede_client_gen})
  target_include_directories(layer-client PRIVATE ${ede_proto_dir})
  target_compile_options(layer-client PRIVATE -Wall -Wextra ${ede_sanitize})
  target_link_options(layer-client PRIVATE ${ede_sanitize})
  target_link_libraries(layer-client PRIVATE PkgConfig::WAYLAND_CLIENT)
  add_test(NAME layers COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/layers.sh $<TARGET_FILE:ede-compositor>
    $<TARGET_FILE:layer-client> ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
  set_tests_properties(layers PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
  # Test client for windows (xdg-shell and xdg-decoration) and the windows test.
  add_executable(window-client tests/window_client.c ${ede_client_gen})
  target_include_directories(window-client PRIVATE ${ede_proto_dir})
  target_compile_options(window-client PRIVATE -Wall -Wextra ${ede_sanitize})
  target_link_options(window-client PRIVATE ${ede_sanitize})
  target_link_libraries(window-client PRIVATE PkgConfig::WAYLAND_CLIENT)
  add_test(NAME windows COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/windows.sh $<TARGET_FILE:ede-compositor>
    $<TARGET_FILE:window-client> ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
  set_tests_properties(windows PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)
  # Test client for the taskbar and pager protocols and the workspaces test.
  add_executable(shell-client tests/shell_client.c ${ede_client_gen})
  target_include_directories(shell-client PRIVATE ${ede_proto_dir})
  target_compile_options(shell-client PRIVATE -Wall -Wextra ${ede_sanitize})
  target_link_options(shell-client PRIVATE ${ede_sanitize})
  target_link_libraries(shell-client PRIVATE PkgConfig::WAYLAND_CLIENT)
  add_test(NAME workspaces COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/workspaces.sh $<TARGET_FILE:ede-compositor>
    $<TARGET_FILE:window-client> $<TARGET_FILE:shell-client> ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
  set_tests_properties(workspaces PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)
  add_test(NAME a11y COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/a11y.sh $<TARGET_FILE:ede-compositor>
    $<TARGET_FILE:window-client> ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/a11y_client.py)
  set_tests_properties(a11y PROPERTIES TIMEOUT 180 SKIP_RETURN_CODE 77)
  # Test client for the daily-session protocols (8.1.6) and the session test.
  add_executable(session-client tests/session_client.c ${ede_client_gen})
  target_include_directories(session-client PRIVATE ${ede_proto_dir})
  target_compile_options(session-client PRIVATE -Wall -Wextra ${ede_sanitize})
  target_link_options(session-client PRIVATE ${ede_sanitize})
  target_link_libraries(session-client PRIVATE PkgConfig::WAYLAND_CLIENT)
  add_test(NAME session COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/session.sh $<TARGET_FILE:ede-compositor>
    $<TARGET_FILE:session-client> ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py
    $<TARGET_FILE:layer-client>)
  set_tests_properties(session PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
else()
  message(STATUS "layer-client and the layers test need wayland-client and wayland-protocols: skipped")
endif()

# IPC and startup: commands and replies through the socket, `ready`, the timeout.
add_test(NAME ipc COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc.sh $<TARGET_FILE:ede-compositor>
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
add_test(NAME startup COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/startup.sh $<TARGET_FILE:ede-compositor>
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
set_tests_properties(ipc startup PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)

# Output settings: the IPC keys and wlr-output-management, driven with wlr-randr.
add_test(NAME outputs COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/outputs.sh $<TARGET_FILE:ede-compositor>
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
set_tests_properties(outputs PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)

# With the real applier of ede-core (EDE_CORE_TOOLS=<ede-core build>/tools); skipped without it.
add_test(NAME applier COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/applier.sh $<TARGET_FILE:ede-compositor>)
set_tests_properties(applier PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
