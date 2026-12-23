cmake_minimum_required(VERSION 3.20)
project(ede-camera VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

find_package(JPEG REQUIRED)
find_package(Threads REQUIRED)

# the camera and the files written, with no window (tested by itself)
add_library(ede-camera-core STATIC core/camera.cpp core/record.cpp)
target_include_directories(ede-camera-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-camera-core PRIVATE JPEG::JPEG PUBLIC Threads::Threads ede::edelib)

ede_program(ede-camera SOURCES ede-camera.cpp LIBS ede-camera-core)
ede_translation_strings(ede-camera.cpp)
ede_translations(DOMAIN ede-camera DIR locale)
install(FILES ede-camera.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  # a camera made up for the tests: loaded before the C library, it answers as /dev/video would
  add_library(fake_camera MODULE tests/fake_camera.cpp)
  target_link_libraries(fake_camera PRIVATE ${CMAKE_DL_LIBS} JPEG::JPEG)
  add_executable(test_camera tests/test_camera.cpp)
  target_link_libraries(test_camera PRIVATE ede-camera-core JPEG::JPEG)
  add_test(NAME camera COMMAND test_camera $<TARGET_FILE:fake_camera>)
  # without ffmpeg the part that records is skipped
  set_tests_properties(camera PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
