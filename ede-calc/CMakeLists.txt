cmake_minimum_required(VERSION 3.20)
project(ede-calc VERSION 3.0.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core 3.0 REQUIRED)
endif()

# ede-calc (mirrors ede-calc/Jamfile)
ede_program(ede-calc KIND fltk-bare SOURCES SciCalc.cpp Main.cpp)
ede_manual(doc/ede-calc.txt IMAGES doc/ede-calc.jpg)

install(FILES ede-calc.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
