# themes: one folder per theme, each with a theme.conf
file(GLOB _themes CONFIGURE_DEPENDS LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/*)
foreach(_t ${_themes})
  if(IS_DIRECTORY ${_t} AND EXISTS ${_t}/theme.conf)
    get_filename_component(_name ${_t} NAME)
    install(FILES ${_t}/theme.conf DESTINATION ${EDE_THEMES_DIR}/${_name})
  endif()
endforeach()
