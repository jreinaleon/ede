# API documentation (mirrors doc/Jamfile): doxygen runs inside doc/ because the
# Doxyfile uses paths relative to that directory; the output goes to the build tree.
find_program(DOXYGEN_EXECUTABLE doxygen)
if(DOXYGEN_EXECUTABLE)
  set(abs_top_srcdir ${PROJECT_SOURCE_DIR})
  configure_file(Doxyfile.in ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile.base @ONLY)
  # Later assignments override the included file, so only the output directory changes
  file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile
    "@INCLUDE = \"${CMAKE_CURRENT_BINARY_DIR}/Doxyfile.base\"\nOUTPUT_DIRECTORY = \"${CMAKE_CURRENT_BINARY_DIR}\"\n")
  add_custom_target(doc
    COMMAND ${DOXYGEN_EXECUTABLE} ${CMAKE_CURRENT_BINARY_DIR}/Doxyfile
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Generating API documentation" VERBATIM)
  install(DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/html
          DESTINATION share/doc/edelib-${EDELIB_API_VERSION} OPTIONAL)
endif()
