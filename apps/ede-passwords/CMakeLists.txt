cmake_minimum_required(VERSION 3.20)
project(ede-passwords VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(SECRET REQUIRED IMPORTED_TARGET libsecret-1>=0.20)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

option(EDE_PASSWORDS_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_PASSWORDS_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()

# the Secret Service and the clipboard, with no window (tested by itself)
add_library(ede-passwords-core STATIC core/store.cpp core/clip.cpp)
target_include_directories(ede-passwords-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-passwords-core PRIVATE PkgConfig::SECRET)

ede_program(ede-passwords SOURCES ede-passwords.cpp dialogs.cpp LIBS ede-passwords-core)
ede_translation_strings(ede-passwords.cpp dialogs.cpp)
ede_translations(DOMAIN ede-passwords DIR locale)
install(FILES ede-passwords.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_store tests/test_store.cpp)
  target_link_libraries(test_store PRIVATE ede-passwords-core)
  # against a gnome-keyring of its own, in a private session bus and home; skipped without them
  add_test(NAME store COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/run-with-keyring.sh $<TARGET_FILE:test_store>)
  set_tests_properties(store PROPERTIES TIMEOUT 120 SKIP_RETURN_CODE 77)
endif()
