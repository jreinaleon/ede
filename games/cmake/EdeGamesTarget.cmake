# SPDX-License-Identifier: GPL-2.0-or-later
#
# ede_game_executable(NAME <name> SOURCES <files...> [DATA <files...>] [DATA_SUBDIR <dir>])
#
# Declares one game executable with the project-wide language level,
# strict warnings and optional sanitizers, linked against FLTK 1.4 only.
# Data files listed in DATA are installed under share/ede-games/<DATA_SUBDIR>
# and the compiled-in path EDE_GAMES_DATA_DIR points there.

function(ede_game_executable)
    cmake_parse_arguments(ARG "" "NAME;DATA_SUBDIR" "SOURCES;DATA" ${ARGN})

    if(NOT ARG_NAME OR NOT ARG_SOURCES)
        message(FATAL_ERROR "ede_game_executable: NAME and SOURCES are required")
    endif()

    add_executable(${ARG_NAME} ${ARG_SOURCES})
    target_link_libraries(${ARG_NAME} PRIVATE fltk::fltk fltk::images)
    if(TARGET ede::edelib_gui)
        target_sources(${ARG_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/common/Rounded.cpp)
        target_link_libraries(${ARG_NAME} PRIVATE ede::edelib_gui)
    endif()
    # "--version" (common/Version.h) prints the version of the project
    target_include_directories(${ARG_NAME} PRIVATE ${PROJECT_SOURCE_DIR}/common)
    target_compile_definitions(${ARG_NAME} PRIVATE EDE_PROGRAM_VERSION="${PROJECT_VERSION}")

    if(ARG_DATA_SUBDIR)
        set(_data_dir "${CMAKE_INSTALL_FULL_DATADIR}/ede-games/${ARG_DATA_SUBDIR}")
        target_compile_definitions(${ARG_NAME} PRIVATE
            EDE_GAMES_DATA_DIR="${_data_dir}")
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${ARG_NAME} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -Wold-style-cast -Wnon-virtual-dtor -Wcast-align -Wnull-dereference
            -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough)
        if(EDE_GAMES_WARNINGS_AS_ERRORS)
            target_compile_options(${ARG_NAME} PRIVATE -Werror)
        endif()
    endif()

    if(EDE_GAMES_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${ARG_NAME} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${ARG_NAME} PRIVATE -fsanitize=address,undefined)
    endif()

    install(TARGETS ${ARG_NAME} RUNTIME DESTINATION bin)

    if(ARG_DATA AND ARG_DATA_SUBDIR)
        install(FILES ${ARG_DATA}
            DESTINATION share/ede-games/${ARG_DATA_SUBDIR})
    endif()
endfunction()

# ede_game_translations(DOMAIN <name> DIR <dir>)
#
# Compiles every <lang>.po in DIR into <lang>/LC_MESSAGES/<name>.mo and installs
# it under share/locale. Skipped with a warning when msgfmt is not installed.
function(ede_game_translations)
    cmake_parse_arguments(ARG "" "DOMAIN;DIR" "" ${ARGN})

    file(GLOB po_files CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${ARG_DIR}/*.po")
    if(NOT po_files)
        return()
    endif()

    find_program(MSGFMT_EXECUTABLE msgfmt)
    if(NOT MSGFMT_EXECUTABLE)
        message(WARNING "msgfmt not found: translations of ${ARG_DOMAIN} are not built")
        return()
    endif()

    set(mo_files)
    foreach(po IN LISTS po_files)
        get_filename_component(lang "${po}" NAME_WE)
        set(mo "${CMAKE_CURRENT_BINARY_DIR}/locale/${lang}/LC_MESSAGES/${ARG_DOMAIN}.mo")
        add_custom_command(
            OUTPUT "${mo}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/locale/${lang}/LC_MESSAGES"
            COMMAND ${MSGFMT_EXECUTABLE} -o "${mo}" "${po}"
            DEPENDS "${po}"
            VERBATIM)
        list(APPEND mo_files "${mo}")
        install(FILES "${mo}" DESTINATION share/locale/${lang}/LC_MESSAGES)
    endforeach()

    add_custom_target(${ARG_DOMAIN}-translations ALL DEPENDS ${mo_files})
endfunction()

# ede_game_test(NAME <name> SOURCES <files...> [INCLUDE <dirs...>])
#
# A test program with no FLTK (the rules of a game, tested alone), built with the same
# warnings and sanitizers as the games, and registered with ctest.
function(ede_game_test)
    cmake_parse_arguments(ARG "" "NAME" "SOURCES;INCLUDE" ${ARGN})

    add_executable(${ARG_NAME} ${ARG_SOURCES})
    target_include_directories(${ARG_NAME} PRIVATE ${ARG_INCLUDE})

    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${ARG_NAME} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
            -Wold-style-cast -Wnon-virtual-dtor -Wcast-align -Wnull-dereference
            -Wdouble-promotion -Wformat=2 -Wimplicit-fallthrough)
        if(EDE_GAMES_WARNINGS_AS_ERRORS)
            target_compile_options(${ARG_NAME} PRIVATE -Werror)
        endif()
    endif()

    if(EDE_GAMES_SANITIZERS AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${ARG_NAME} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(${ARG_NAME} PRIVATE -fsanitize=address,undefined)
    endif()

    add_test(NAME ${ARG_NAME} COMMAND ${ARG_NAME})
endfunction()
