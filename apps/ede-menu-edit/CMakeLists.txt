cmake_minimum_required(VERSION 3.20)
project(ede-menu-edit VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT TARGET ede::menu)
  find_package(ede-menu-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# The changes to the .desktop files, with no window (tested by itself)
add_library(ede-menu-edit-core STATIC core/menuedit.cpp)
target_include_directories(ede-menu-edit-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-menu-edit-core PUBLIC ede::edelib_gui)

ede_program(ede-menu-edit SOURCES ede-menu-edit.cpp LIBS ede-menu-edit-core ede::menu)
ede_translation_strings(ede-menu-edit.cpp)
ede_translations(DOMAIN ede-menu-edit DIR locale)
install(FILES ede-menu-edit.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_menuedit tests/test_menuedit.cpp)
  # the start menu's reader, to check that what is written is read back
  target_link_libraries(test_menuedit PRIVATE ede-menu-edit-core ede::menu)
  add_test(NAME menuedit COMMAND test_menuedit ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.menu)
endif()
