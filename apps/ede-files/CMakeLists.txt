cmake_minimum_required(VERSION 3.20)
project(ede-files VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

# The program is ede-files, like the repository (it was efiler, the name of the original,
# until 2026-12-20); app_id and desktop entry carry the same name.
set(FILES_SOURCES
    ede-files.cpp
    EDE_Browser.cpp
    EDE_DirTree.cpp
    EDE_FileDetailsView.cpp
    EDE_FileIconView.cpp
    Flu_Wrap_Group.cpp
    Fl_Icon_Browser.cxx
    OpenWith.cpp
    Properties.cpp
    Util.cpp
    ede_strverscmp.c
    fileops.cpp
    fsops.cpp
    filesystem.cpp
    mailcap.cpp)

ede_program(ede-files SOURCES ${FILES_SOURCES})
ede_translation_strings(${FILES_SOURCES})
ede_translations(DOMAIN ede-files DIR locale)

# The start menu entry (Accessories) and the handler of folders (inode/directory)
install(FILES ede-files.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

# "Home Folder" at the top level of the start menu
install(FILES ede-home.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_fsops tests/test_fsops.cpp fsops.cpp)
  target_compile_features(test_fsops PRIVATE cxx_std_23)
  target_include_directories(test_fsops PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  add_test(NAME fsops COMMAND test_fsops)

  add_executable(test_mailcap tests/test_mailcap.cpp mailcap.cpp)
  target_compile_features(test_mailcap PRIVATE cxx_std_23)
  target_include_directories(test_mailcap PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(test_mailcap PRIVATE ede::edelib)
  add_test(NAME mailcap COMMAND test_mailcap)
endif()
