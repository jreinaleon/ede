cmake_minimum_required(VERSION 3.20)
project(ede-remote VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

find_package(PkgConfig REQUIRED)
pkg_check_modules(VNCCLIENT REQUIRED IMPORTED_TARGET libvncclient)

# Connections, what FreeRDP is given and the VNC session, with no window (tested by themselves)
add_library(ede-remote-core STATIC core/connection.cpp core/vnc.cpp)
target_include_directories(ede-remote-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-remote-core PRIVATE PkgConfig::VNCCLIENT)

ede_program(ede-remote SOURCES ede-remote.cpp viewer.cpp LIBS ede-remote-core)
ede_translation_strings(ede-remote.cpp viewer.cpp)
ede_translations(DOMAIN ede-remote DIR locale)
install(FILES ede-remote.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_remote tests/test_remote.cpp)
  target_link_libraries(test_remote PRIVATE ede-remote-core)
  add_test(NAME remote COMMAND test_remote)
  set_tests_properties(remote PROPERTIES TIMEOUT 60)
  # a VNC server of libvncserver to connect to
  pkg_check_modules(VNCSERVER IMPORTED_TARGET libvncserver)
  if(VNCSERVER_FOUND)
    find_package(Threads REQUIRED)
    add_executable(test_vnc tests/test_vnc.cpp)
    target_link_libraries(test_vnc PRIVATE ede-remote-core PkgConfig::VNCSERVER Threads::Threads)
    add_test(NAME vnc COMMAND test_vnc)
    set_tests_properties(vnc PROPERTIES TIMEOUT 60)
  endif()
endif()
