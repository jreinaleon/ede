install(DIRECTORY languages DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-glimmer
        FILES_MATCHING PATTERN "*.lang")
install(DIRECTORY scripts DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-glimmer
        FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE
                         GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

# Desktop entry and icons.
install(FILES ede-glimmer.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
foreach(size 16 32 48 64 128)
  install(FILES icons/ede-glimmer-${size}.png
          DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
          RENAME ede-glimmer.png)
endforeach()
install(FILES icons/ede-glimmer.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
# The window icon is loaded from here.
install(FILES icons/ede-glimmer-48.png DESTINATION ${CMAKE_INSTALL_DATADIR}/ede-glimmer/icons)

# Manual page.
install(FILES ede-glimmer.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
