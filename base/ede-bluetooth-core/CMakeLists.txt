cmake_minimum_required(VERSION 3.20)
project(ede-bluetooth-core VERSION 2.99.0 LANGUAGES C CXX)

# The BlueZ client of the Bluetooth applet and the devices dialog. A static library.
if(NOT TARGET ede::edelib_dbus)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(ede_bluez STATIC BluetoothClient.cpp)
add_library(ede::bluez ALIAS ede_bluez)
set_target_properties(ede_bluez PROPERTIES EXPORT_NAME bluez POSITION_INDEPENDENT_CODE ON)
target_include_directories(ede_bluez
  PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
         "$<INSTALL_INTERFACE:include/ede-bluetooth-core>")
target_link_libraries(ede_bluez PUBLIC ede::edelib_dbus)
target_compile_options(ede_bluez PRIVATE -Wall -Wextra)

include(GNUInstallDirs)
install(TARGETS ede_bluez EXPORT ede-bluetooth-core-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES BluetoothClient.h DESTINATION include/ede-bluetooth-core)
install(EXPORT ede-bluetooth-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-bluetooth-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-bluetooth-coreConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-bluetooth-coreConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-bluetooth-core)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-bluetooth-coreConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-bluetooth-coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-bluetooth-coreConfigVersion.cmake
        DESTINATION lib/cmake/ede-bluetooth-core)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_bluetooth tests/test_bluetooth.cpp)
  target_link_libraries(test_bluetooth PRIVATE ede_bluez)
  add_test(NAME bluetooth COMMAND test_bluetooth)
  # the client and the agent against a fake BlueZ: it needs dbus-daemon, dbus-python and PyGObject
  find_program(EDE_DBUS_DAEMON dbus-daemon)
  find_program(EDE_PYTHON_DBUS NAMES python3)
  if(EDE_PYTHON_DBUS)
    execute_process(COMMAND ${EDE_PYTHON_DBUS} -c "import dbus, gi" RESULT_VARIABLE _no_dbus ERROR_QUIET)
  endif()
  if(EDE_DBUS_DAEMON AND EDE_PYTHON_DBUS AND NOT _no_dbus)
    add_test(NAME bluez COMMAND ${EDE_PYTHON_DBUS} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.py
             $<TARGET_FILE:test_bluetooth>)
  endif()
endif()
