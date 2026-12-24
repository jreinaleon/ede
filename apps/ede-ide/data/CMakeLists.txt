install(DIRECTORY languages DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-ide
        FILES_MATCHING PATTERN "*.lang")
install(DIRECTORY toolbar DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-ide
        FILES_MATCHING PATTERN "*.svg")
install(DIRECTORY scripts DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-ide
        FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                         GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# Desktop entry and icons.
install(FILES ede-ide.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 32 48 64 128)
  install(FILES icons/ede-ide-${size}.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
          RENAME ede-ide.png)
endforeach()
install(FILES icons/ede-ide.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# The window icon is loaded from here.
install(FILES icons/ede-ide-48.png DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-ide/icons)

# Manual page.
install(FILES ede-ide.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
