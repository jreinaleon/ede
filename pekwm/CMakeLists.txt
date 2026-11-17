# pekwm (mirrors pekwm/Jamfile)
set(_src
  ActionHandler.cc ActionMenu.cc Atoms.cc AutoProperties.cc CfgParser.cc CfgParserKey.cc CfgParserSource.cc
  Client.cc CmdDialog.cc ColorHandler.cc Compat.cc Completer.cc Config.cc DecorMenu.cc DockApp.cc FontHandler.cc
  Frame.cc FrameListMenu.cc Harbour.cc HarbourMenu.cc ImageHandler.cc InputDialog.cc KeyGrabber.cc main.cc
  ManagerWindows.cc MenuHandler.cc Observable.cc PDecor.cc PFont.cc PImage.cc PImageIcon.cc PImageLoaderJpeg.cc
  PImageLoaderPng.cc PImageLoaderXpm.cc PixmapHandler.cc PMenu.cc PScreen.cc PTexturePlain.cc PWinObj.cc
  PWinObjReference.cc RegexString.cc ScreenResources.cc SearchDialog.cc StatusWindow.cc TextureHandler.cc Theme.cc
  Util.cc WindowManager.cc WORefMenu.cc WorkspaceIndicator.cc Workspaces.cc)
add_executable(pekwm ${_src})
target_compile_definitions(pekwm PRIVATE
  "DATADIR=\"${CMAKE_INSTALL_PREFIX}/${EDE_DATA_DIR}\""
  "SYSCONFDIR=\"${CMAKE_INSTALL_PREFIX}/${PEKWM_CONFIG_DIR}\""
  "VERSION=\"0.1.13\"")
# Several sources include "../config.h" (autotools put config.h in the source tree). The binary directory of
# this subdirectory makes that path resolve to the generated config.h of the parent build directory.
target_include_directories(pekwm PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_options(pekwm PRIVATE ${PEKWM_CXXFLAGS_LIST})
target_link_libraries(pekwm PRIVATE ${PEKWM_LIBS})
install(TARGETS pekwm RUNTIME DESTINATION ${EDE_BIN_DIR})
