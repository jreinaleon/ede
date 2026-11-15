# icon themes (mirrors data/icon-themes/Jamfile). Converting the SVG sources to PNG (BUILD_ICON_THEMES in Jam,
# off by default) is not done here; only the PNG files that already exist are installed.
option(EDE_INSTALL_ICON_THEMES "Install the edeneu icon theme" ON)
if(EDE_INSTALL_ICON_THEMES)
  set(_sizes 16 22 32 48 64 128)
  set(_categories actions apps categories devices emblems mimetypes places status)
  foreach(_size IN LISTS _sizes)
    foreach(_cat IN LISTS _categories)
      set(_dir edeneu/${_size}x${_size}/${_cat})
      file(GLOB _png CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${_dir}/*.png)
      if(_png)
        install(FILES ${_png} DESTINATION ${EDE_ICON_DIR}/${_dir})
      endif()
    endforeach()
  endforeach()
  install(FILES edeneu/index.theme DESTINATION ${EDE_ICON_DIR}/edeneu)
endif()

# keyboard flags are always installed
file(GLOB _kbflags CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/kbflags/21x14/*.png)
install(FILES ${_kbflags} DESTINATION ${EDE_ICON_DIR}/kbflags/21x14)
