cmake_minimum_required(VERSION 3.20)
project(ede-player VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(nlohmann_json 3 REQUIRED)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# mpv and its IPC, with no window (tested by itself)
add_library(ede-player-core STATIC core/mpv.cpp)
target_include_directories(ede-player-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-player-core PUBLIC nlohmann_json::nlohmann_json)

ede_program(ede-player SOURCES ede-player.cpp LIBS ede-player-core)
ede_translation_strings(ede-player.cpp)
ede_translations(DOMAIN ede-player DIR locale)
install(FILES ede-player.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_mpv tests/test_mpv.cpp)
  target_link_libraries(test_mpv PRIVATE ede-player-core)
  add_test(NAME mpv COMMAND test_mpv)
  set_tests_properties(mpv PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()
