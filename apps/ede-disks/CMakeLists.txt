cmake_minimum_required(VERSION 3.20)
project(ede-disks VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# udisks2: what it says and what it is asked to do, with no window (tested by itself)
add_library(ede-disks-core STATIC core/model.cpp core/ops.cpp)
target_include_directories(ede-disks-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-disks-core PUBLIC ede::edelib_dbus)

ede_program(ede-disks SOURCES ede-disks.cpp dialogs.cpp LIBS ede-disks-core)
ede_translation_strings(ede-disks.cpp dialogs.cpp)
ede_translations(DOMAIN ede-disks DIR locale)
install(FILES ede-disks.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_model tests/test_model.cpp)
  target_link_libraries(test_model PRIVATE ede-disks-core)
  add_test(NAME model COMMAND test_model)
  set_tests_properties(model PROPERTIES TIMEOUT 60)
  # against a real udisks2 and a loop device: it needs root, and is skipped otherwise
  add_executable(test_udisks tests/test_udisks.cpp)
  target_link_libraries(test_udisks PRIVATE ede-disks-core)
  add_test(NAME udisks COMMAND test_udisks)
  set_tests_properties(udisks PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
endif()
