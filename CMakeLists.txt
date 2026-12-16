# ede-compositor: the EDE Wayland compositor, on top of wlroots. GPL-2+.
cmake_minimum_required(VERSION 3.25)
project(ede-compositor VERSION 0.0.1 LANGUAGES C)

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
  src/output.c
  src/view.c
  src/input.c)
target_compile_definitions(ede-compositor PRIVATE WLR_USE_UNSTABLE _GNU_SOURCE)
target_compile_options(ede-compositor PRIVATE
  ${ede_warnings} ${ede_hardening} ${ede_fortify} ${ede_sanitize} ${ede_analyzer})
target_link_options(ede-compositor PRIVATE ${ede_link} ${ede_sanitize})
target_link_libraries(ede-compositor PRIVATE PkgConfig::WLROOTS PkgConfig::WAYLAND_SERVER
  PkgConfig::XKBCOMMON)

install(TARGETS ede-compositor RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# --- Tests ---
enable_testing()
# The IPC parser (no wlroots): unit tests and a fuzz smoke test, also under ASan/UBSan.
add_executable(ipc-parse-test tests/ipc_parse_test.c tests/fuzz_ipc.c src/ipc_parse.c)
target_compile_options(ipc-parse-test PRIVATE
  ${ede_warnings} ${ede_hardening} ${ede_fortify} ${ede_sanitize} ${ede_analyzer})
target_link_options(ipc-parse-test PRIVATE ${ede_link} ${ede_sanitize})
add_test(NAME ipc-parse COMMAND ipc-parse-test)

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

# IPC and startup: commands and replies through the socket, `ready`, the timeout.
add_test(NAME ipc COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc.sh $<TARGET_FILE:ede-compositor>
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
add_test(NAME startup COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/startup.sh $<TARGET_FILE:ede-compositor>
  ${CMAKE_CURRENT_SOURCE_DIR}/tests/ipc_client.py)
set_tests_properties(ipc startup PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)

# With the real applier of ede-core (EDE_CORE_TOOLS=<ede-core build>/tools); skipped without it.
add_test(NAME applier COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/applier.sh $<TARGET_FILE:ede-compositor>)
set_tests_properties(applier PROPERTIES TIMEOUT 60 SKIP_RETURN_CODE 77)
