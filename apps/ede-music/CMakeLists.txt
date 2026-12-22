cmake_minimum_required(VERSION 3.20)
project(ede-music VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# The protocol of mpd and the user's own server, with no window (tested by itself)
add_library(ede-music-core STATIC core/mpd.cpp core/server.cpp)
target_include_directories(ede-music-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-music SOURCES ede-music.cpp LIBS ede-music-core)
ede_translation_strings(ede-music.cpp)
ede_translations(DOMAIN ede-music DIR locale)
install(FILES ede-music.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_mpd tests/test_mpd.cpp)
  target_link_libraries(test_mpd PRIVATE ede-music-core)
  add_test(NAME mpd COMMAND test_mpd)
  set_tests_properties(mpd PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 60)
endif()
