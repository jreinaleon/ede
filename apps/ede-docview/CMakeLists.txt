cmake_minimum_required(VERSION 3.20)
project(ede-docview VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)

find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER REQUIRED IMPORTED_TARGET poppler-glib cairo)

# The document and the layout of its pages, with no window (tested by itself)
add_library(ede-docview-core STATIC core/document.cpp core/layout.cpp)
target_include_directories(ede-docview-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-docview-core PUBLIC PkgConfig::POPPLER)

ede_program(ede-docview SOURCES ede-docview.cpp view.cpp LIBS ede-docview-core)
ede_translation_strings(ede-docview.cpp view.cpp)
ede_translations(DOMAIN ede-docview DIR locale)
install(FILES ede-docview.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_document tests/test_document.cpp)
  target_link_libraries(test_document PRIVATE ede-docview-core)
  add_test(NAME document COMMAND test_document)
  set_tests_properties(document PROPERTIES TIMEOUT 60)
endif()
