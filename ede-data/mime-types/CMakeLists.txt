# mime types (mirrors InstallEdeMimeFiles): install the package and refresh the database if the tool exists
install(FILES x-fluid.xml DESTINATION ${EDE_MIME_DIR}/packages)
find_program(UPDATE_MIME_DATABASE update-mime-database)
if(UPDATE_MIME_DATABASE)
  install(CODE "set(_umd \"${UPDATE_MIME_DATABASE}\")\nset(_mime_dir \"${EDE_MIME_DIR}\")")
  install(CODE [[
    execute_process(COMMAND "${_umd}" "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/${_mime_dir}")
  ]])
endif()
