# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: LGPL-2.0-or-later
#
# The version of an EDE component.
#
# WHY: all the components of one release share the same x.y (the series); only the third digit
# differs, and it is not written by hand anywhere: it is the number of commits since the start
# tag of the series. The only place where a version is defined is `project(... VERSION x.y.0)`
# in the CMakeLists.txt of the component; everything else (config.h, the .pc files, the
# libraries, `--version`) is generated from it.
# See docs/rules/versions-and-headers.md in the `ede` repository. Do not write a version by hand.
#
#   include(EdeVersion.cmake)
#   ede_git_version()      # after project(): sets PROJECT_VERSION, PROJECT_VERSION_PATCH,
#                          # EDE_VERSION (x.y.z) and EDE_SERIES (x.y)
#
# Where the third digit comes from, in this order:
#   1. `git describe --tags --long --match 'v*.*.0'` run in the source directory: the tag
#      `v<x.y>.0` marks the start of the series and the number after it is the third digit.
#      The tag must be the one of the series of project(VERSION); a tag of another series is
#      ignored. CI needs the full history and the tags (actions/checkout with fetch-depth: 0).
#   2. Inside the tree of `ede` (the component is a subtree: no .git in its folder): the number
#      of commits that touch the component's folder since the tag `v<x.y>.0` of `ede`.
#   3. A file `.ede-version` in the source directory with one line `x.y.z`, written when a
#      tarball is made (a tarball has no .git). Its x.y must be the one of project(VERSION).
#   4. The third digit of project(VERSION), that is 0.

function(ede_git_version)
  set(_x ${PROJECT_VERSION_MAJOR})
  set(_y ${PROJECT_VERSION_MINOR})
  set(_z ${PROJECT_VERSION_PATCH})
  if(_z STREQUAL "")
    set(_z 0)
  endif()

  set(_found FALSE)
  find_package(Git QUIET)
  if(GIT_FOUND AND EXISTS "${PROJECT_SOURCE_DIR}/.git")
    execute_process(
      COMMAND ${GIT_EXECUTABLE} describe --tags --long --match "v*.*.0"
      WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
      OUTPUT_VARIABLE _desc ERROR_QUIET RESULT_VARIABLE _rc OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(_rc EQUAL 0 AND _desc MATCHES "^v([0-9]+)\\.([0-9]+)\\.0-([0-9]+)-g[0-9a-f]+$")
      if(CMAKE_MATCH_1 STREQUAL _x AND CMAKE_MATCH_2 STREQUAL _y)
        set(_z ${CMAKE_MATCH_3})
        set(_found TRUE)
      endif()
    endif()
  endif()

  # 2. the subtree case: the folder is part of the repository `ede`, so count the commits of
  #    this folder since the series tag of `ede`
  if(NOT _found AND GIT_FOUND AND NOT EXISTS "${PROJECT_SOURCE_DIR}/.git")
    execute_process(
      COMMAND ${GIT_EXECUTABLE} rev-parse -q --verify "refs/tags/v${_x}.${_y}.0^{commit}"
      WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
      OUTPUT_VARIABLE _tag_sha ERROR_QUIET RESULT_VARIABLE _rc OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(_rc EQUAL 0 AND NOT _tag_sha STREQUAL "")
      execute_process(
        COMMAND ${GIT_EXECUTABLE} rev-list --count ${_tag_sha}..HEAD -- .
        WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
        OUTPUT_VARIABLE _count ERROR_QUIET RESULT_VARIABLE _rc2 OUTPUT_STRIP_TRAILING_WHITESPACE)
      if(_rc2 EQUAL 0 AND _count MATCHES "^[0-9]+$")
        set(_z ${_count})
        set(_found TRUE)
      endif()
    endif()
  endif()

  if(NOT _found AND EXISTS "${PROJECT_SOURCE_DIR}/.ede-version")
    file(STRINGS "${PROJECT_SOURCE_DIR}/.ede-version" _file LIMIT_COUNT 1)
    if(_file MATCHES "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
      if(CMAKE_MATCH_1 STREQUAL _x AND CMAKE_MATCH_2 STREQUAL _y)
        set(_z ${CMAKE_MATCH_3})
      endif()
    endif()
  endif()

  set(_full ${_x}.${_y}.${_z})
  set(PROJECT_VERSION_PATCH ${_z} PARENT_SCOPE)
  set(PROJECT_VERSION ${_full} PARENT_SCOPE)
  set(${PROJECT_NAME}_VERSION ${_full} PARENT_SCOPE)
  set(${PROJECT_NAME}_VERSION_PATCH ${_z} PARENT_SCOPE)
  set(EDE_VERSION ${_full} PARENT_SCOPE)
  set(EDE_SERIES ${_x}.${_y} PARENT_SCOPE)
endfunction()
