cmake_minimum_required(VERSION 3.20)
project(ede-logs VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

find_package(nlohmann_json 3 REQUIRED)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# journalctl and its output, with no window (tested by itself)
add_library(ede-logs-core STATIC core/journal.cpp)
target_include_directories(ede-logs-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-logs-core PRIVATE nlohmann_json::nlohmann_json)

ede_program(ede-logs SOURCES ede-logs.cpp LIBS ede-logs-core)
ede_translation_strings(ede-logs.cpp)
ede_translations(DOMAIN ede-logs DIR locale)
install(FILES ede-logs.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_journal tests/test_journal.cpp)
  target_link_libraries(test_journal PRIVATE ede-logs-core)
  add_test(NAME journal COMMAND test_journal)
  set_tests_properties(journal PROPERTIES TIMEOUT 60)
endif()
