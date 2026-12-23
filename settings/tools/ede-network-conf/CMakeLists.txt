cmake_minimum_required(VERSION 3.20)
project(ede-network-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT TARGET ede::nmclient)
  find_package(ede-network-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

ede_program(ede-network-conf SOURCES ede-network-conf.cpp LIBS ede::nmclient)
ede_translation_strings(ede-network-conf.cpp)
ede_translations(DOMAIN ede-network-conf DIR locale)
install(FILES ede-network-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
