cmake_minimum_required(VERSION 3.20)
project(ede-bluetooth-conf VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
if(NOT TARGET ede::bluez)
  find_package(ede-bluetooth-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

ede_program(ede-bluetooth-conf SOURCES ede-bluetooth-conf.cpp LIBS ede::bluez)
ede_translation_strings(ede-bluetooth-conf.cpp)
ede_translations(DOMAIN ede-bluetooth-conf DIR locale)
install(FILES ede-bluetooth-conf.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
