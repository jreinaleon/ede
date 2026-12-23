cmake_minimum_required(VERSION 3.20)
project(ede-alarms VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# what is done with no window (tested by itself)
add_library(ede-alarms-core STATIC core/alarms.cpp)
target_include_directories(ede-alarms-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-alarms-core PUBLIC ede::edelib) # edelib/Handle.h

ede_program(ede-alarms SOURCES ede-alarms.cpp window.cpp ring.cpp watch.cpp LIBS ede-alarms-core)
ede_translation_strings(ede-alarms.cpp window.cpp ring.cpp watch.cpp)
ede_translations(DOMAIN ede-alarms DIR locale)
install(FILES ede-alarms.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_alarms tests/test_alarms.cpp)
  target_link_libraries(test_alarms PRIVATE ede-alarms-core)
  add_test(NAME alarms COMMAND test_alarms)
  set_tests_properties(alarms PROPERTIES TIMEOUT 60)
endif()
