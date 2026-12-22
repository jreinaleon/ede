cmake_minimum_required(VERSION 3.20)
project(epad VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core and ede-editor-core. Inside a bigger tree the rules
# are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT TARGET ede::editor)
  find_package(ede-editor-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra)

set(_src epad.cpp)
ede_program(epad SOURCES ${_src} LIBS ede::editor)
ede_translation_strings(${_src})
ede_translations(DOMAIN epad DIR locale)
install(FILES epad.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
