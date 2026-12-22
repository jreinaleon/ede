cmake_minimum_required(VERSION 3.20)
project(ede-calendar VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

# The iCalendar files, with no window (tested by itself)
add_library(ede-calendar-core STATIC core/ics.cpp)
target_include_directories(ede-calendar-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)

ede_program(ede-calendar SOURCES ede-calendar.cpp LIBS ede-calendar-core)
ede_translation_strings(ede-calendar.cpp)
ede_translations(DOMAIN ede-calendar DIR locale)
install(FILES ede-calendar.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_ics tests/test_ics.cpp)
  target_link_libraries(test_ics PRIVATE ede-calendar-core)
  add_test(NAME ics COMMAND test_ics)
endif()
