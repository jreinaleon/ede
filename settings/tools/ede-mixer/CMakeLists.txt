cmake_minimum_required(VERSION 3.20)
project(ede-mixer VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# The talk with pactl, with no window (tested by itself)
add_library(ede-mixer-core STATIC core/pactl.cpp)
target_include_directories(ede-mixer-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-mixer SOURCES ede-mixer.cpp LIBS ede-mixer-core)
ede_translation_strings(ede-mixer.cpp)
ede_translations(DOMAIN ede-mixer DIR locale)
install(FILES ede-mixer.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_pactl tests/test_pactl.cpp)
  target_link_libraries(test_pactl PRIVATE ede-mixer-core)
  add_test(NAME pactl COMMAND test_pactl)
endif()
