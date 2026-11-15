# splash themes (mirrors evoke/splash-themes/*/Jamfile): every *.png is installed
foreach(_theme scape standard)
  file(GLOB _png CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${_theme}/*.png)
  install(FILES ${_png} DESTINATION ${EDE_THEMES_DIR}/splash-themes/${_theme})
endforeach()
