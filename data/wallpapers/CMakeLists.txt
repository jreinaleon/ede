# wallpapers (mirrors data/wallpapers/Jamfile)
file(GLOB _jpg CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.jpg)
install(FILES ${_jpg} DESTINATION ${EDE_WALLPAPERS_DIR})
