cmake_minimum_required(VERSION 3.20)
project(ede-office-core VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()
find_package(PkgConfig REQUIRED)
pkg_check_modules(CMARK REQUIRED IMPORTED_TARGET libcmark)

option(EDE_OFFICE_CORE_SANITIZE "Build with AddressSanitizer and UBSan" OFF)
if(EDE_OFFICE_CORE_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address,undefined)
endif()
add_compile_options(-Wextra -Wpedantic)

# The two libraries use neither FLTK nor edelib: text in, text out. Their messages have a text
# domain of their own, bound by Tr.h.
set(EDE_OFFICE_INCLUDE_DIR include/ede-office-core)
function(ede_office_library name)
  add_library(${name} SHARED ${ARGN})
  add_library(ede::${name} ALIAS ${name})
  target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}
    PUBLIC $<INSTALL_INTERFACE:${EDE_OFFICE_INCLUDE_DIR}>)
  target_compile_definitions(${name} PRIVATE "EDE_OFFICE_LOCALE_DIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}/locale\"")
  set_target_properties(${name} PROPERTIES VERSION ${EDE_VERSION} SOVERSION ${PROJECT_VERSION_MAJOR})
  install(TARGETS ${name} EXPORT ede-office-core-targets LIBRARY DESTINATION ${EDE_LIB_DIR})
endfunction()

ede_office_library(edesheet calc/csv.cpp calc/sheet.cpp)
target_include_directories(edesheet PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/calc>)

ede_office_library(edemark writer/markdown.cpp)
target_include_directories(edemark PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/writer>)
target_link_libraries(edemark PUBLIC edesheet PRIVATE PkgConfig::CMARK)

# not ede_program(): it needs no FLTK
add_executable(edesheet-eval calc/edesheet-eval.cpp)
target_include_directories(edesheet-eval PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(edesheet-eval PRIVATE "EDE_PROGRAM_VERSION=\"${EDE_VERSION}\""
  "EDE_OFFICE_LOCALE_DIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}/locale\"")
target_link_libraries(edesheet-eval PRIVATE edesheet)
install(TARGETS edesheet-eval RUNTIME DESTINATION ${EDE_BIN_DIR})

ede_translation_strings(calc/edesheet-eval.cpp writer/markdown.cpp)
ede_translations(DOMAIN ede-office-core DIR locale)

# ---------------------------------------------------------------- find_package(ede-office-core)
install(FILES calc/csv.h calc/sheet.h writer/markdown.h DESTINATION ${EDE_OFFICE_INCLUDE_DIR})
install(EXPORT ede-office-core-targets NAMESPACE ede:: DESTINATION lib/cmake/ede-office-core)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/ede-office-coreConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/ede-office-coreConfig.cmake
  INSTALL_DESTINATION lib/cmake/ede-office-core)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/ede-office-coreConfigVersion.cmake
  VERSION ${EDE_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/ede-office-coreConfig.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/ede-office-coreConfigVersion.cmake
        DESTINATION lib/cmake/ede-office-core)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
