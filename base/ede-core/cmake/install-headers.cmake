# Install the headers (mirrors edelib/Jamfile)
set(_hdr_core
  Config.h Db.h Debug.h DesktopFile.h
  ClockFormat.h Fold.h LocalPath.h MimeApps.h Week.h CompositorSession.h IconTheme.h LabwcSession.h MimeType.h
  Namespace.h Nls.h Resource.h Run.h Backlight.h Handle.h
   StrUtil.h Util.h Xml.h for-each-macro.h edelib-global.h)

set(_hdr_gui
  DirWatch.h Ede.h ExpandableGroup.h FontFind.h
  ForeignCallback.h IconLoader.h MessageBox.h SingleInstance.h
  ImageOps.h Rounded.h SizeFormat.h Child.h ToolBar.h UserDirs.h Window.h WindowUtils.h)

set(_hdr_dbus SdbusFltk.h)

list(TRANSFORM _hdr_core PREPEND "${PROJECT_SOURCE_DIR}/edelib/")
list(TRANSFORM _hdr_gui PREPEND "${PROJECT_SOURCE_DIR}/edelib/")
list(TRANSFORM _hdr_dbus PREPEND "${PROJECT_SOURCE_DIR}/edelib/")

install(FILES ${_hdr_core} ${_hdr_gui} DESTINATION include/edelib)
# Generated headers live in the build directory
install(FILES ${PROJECT_BINARY_DIR}/edelib/Version.h
              ${PROJECT_BINARY_DIR}/edelib/edelib-config.h
        DESTINATION include/edelib)
if(TARGET edelib_dbus)
  install(FILES ${_hdr_dbus} DESTINATION include/edelib)
endif()
