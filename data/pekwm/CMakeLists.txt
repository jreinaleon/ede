# pekwm data (mirrors data/pekwm/Jamfile and its subdirectories)
install(FILES autoproperties autoproperties_typerules config keys menu mouse start vars
        DESTINATION ${PEKWM_CONFIG_DIR})
install(PROGRAMS scripts/pekwm_themeset.sh scripts/pekwm_ws_menu.sh DESTINATION ${PEKWM_DATA_DIR}/scripts)
# the default-plain theme exists in the tree but is not installed, as in Jam
foreach(_theme default pekwm)
  file(GLOB _png CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/themes/${_theme}/*.png)
  install(FILES ${_png} themes/${_theme}/theme DESTINATION ${PEKWM_DATA_DIR}/themes/${_theme})
endforeach()
