cmake_minimum_required(VERSION 3.20)
project(ede-calc VERSION 2.99.0 LANGUAGES C CXX)

# ede-calc needs only FLTK, so it builds in two ways:
#  - with EDE's rules (ede-core installed, or inside the EDE tree): ede_program() and the manual;
#  - on its own, against any FLTK 1.4: plain CMake, no ede-core (fallback below).
if(NOT COMMAND ede_program)
  find_package(ede-core QUIET)
endif()

if(COMMAND ede_program)
  ede_program(ede-calc KIND fltk-bare SOURCES SciCalc.cpp Main.cpp)
  ede_manual(doc/ede-calc.txt IMAGES doc/ede-calc.jpg)
  install(FILES ede-calc.desktop DESTINATION ${EDE_APPLICATIONS_DIR})
else()
  message(STATUS "ede-core not found: building ede-calc with plain CMake (FLTK only)")
  set(CMAKE_CXX_STANDARD 23)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
  find_package(FLTK 1.4 CONFIG REQUIRED)
  include(GNUInstallDirs)
  add_executable(ede-calc SciCalc.cpp Main.cpp)
  # what "ede-calc --version" prints (the git-derived third digit needs ede-core: it is 0 here)
  target_compile_definitions(ede-calc PRIVATE "EDE_PROGRAM_VERSION=\"${PROJECT_VERSION}\"")
  target_link_libraries(ede-calc PRIVATE fltk::fltk)
  install(TARGETS ede-calc RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES ede-calc.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
endif()
