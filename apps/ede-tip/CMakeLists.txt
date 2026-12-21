cmake_minimum_required(VERSION 3.20)
project(ede-tip VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# ede-tip (mirrors ede-tip/Jamfile)
set(_src Fortune.cpp ede-tip.cpp)
ede_program(ede-tip SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-tip DIR locale)
ede_manual(doc/ede-tip.txt IMAGES doc/ede-tip.jpg)

# The tip compiler is installed too, as in Jam (ProgramBare without "noinstall")
ede_program(ede-tip-compiler KIND bare LIBS m SOURCES ede-tip-compiler.c)

# Compile the fortune file into tips/ede.dat (in the build directory, not the source tree)
set(_dat ${CMAKE_CURRENT_BINARY_DIR}/tips/ede.dat)
add_custom_command(OUTPUT ${_dat}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/tips
  COMMAND ede-tip-compiler -s ${CMAKE_CURRENT_SOURCE_DIR}/tips/ede ${_dat}
  DEPENDS ede-tip-compiler ${CMAKE_CURRENT_SOURCE_DIR}/tips/ede VERBATIM)
add_custom_target(ede-tips ALL DEPENDS ${_dat})
install(FILES ${_dat} tips/ede DESTINATION ${EDE_TIPS_DIR})

install(FILES ede-tip.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
