cmake_minimum_required(VERSION 3.20)
project(ede-network-core VERSION 2.99.0 LANGUAGES C CXX)

# The NetworkManager client of the network applet and the connections dialog. A static library.
if(NOT TARGET ede::edelib_dbus)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(ede_nmclient STATIC NetworkClient.cpp)
add_library(ede::nmclient ALIAS ede_nmclient)
set_target_properties(ede_nmclient PROPERTIES EXPORT_NAME nmclient POSITION_INDEPENDENT_CODE ON)
target_include_directories(ede_nmclient
  PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
         "$<INSTALL_INTERFACE:include/ede-network-core>")
target_link_libraries(ede_nmclient PUBLIC ede::edelib_dbus)
target_compile_options(ede_nmclient PRIVATE -Wall -Wextra)

include(GNUInstallDirs)
install(TARGETS ede_nmclient EXPORT ede-network-core-targets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES NetworkClient.h DESTINATION include/ede-network-core)
install(EXPORT ede-network-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-network-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-network-coreConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-network-coreConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-network-core)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-network-coreConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-network-coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-network-coreConfigVersion.cmake
        DESTINATION lib/cmake/ede-network-core)

include(CTest)
if(BUILD_TESTING)
  add_executable(test_network tests/test_network.cpp)
  target_link_libraries(test_network PRIVATE ede_nmclient)
  add_test(NAME network COMMAND test_network)
endif()
