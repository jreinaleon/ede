cmake_minimum_required(VERSION 3.20)
project(ede-terminal VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(ede-term-core REQUIRED)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

ede_program(ede-terminal SOURCES ede-terminal.cpp TabBar.cpp LIBS ede::term)
ede_translation_strings(ede-terminal.cpp)
ede_translations(DOMAIN ede-terminal DIR locale)
install(FILES ede-terminal.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
