# desktop links (mirrors data/desktop-links/Jamfile, rule InstallIfEmpty)
# The script copies ede-xterm.desktop to ~/Desktop when that directory has no .desktop files.
# Jam ran it while building; here it runs when installing. It works on the $HOME of whoever installs,
# so it is skipped for staged installs (DESTDIR). It can also be run by hand with the desktop-links target.
install(CODE "set(_ede_dl_script \"${CMAKE_CURRENT_SOURCE_DIR}/install-in-desktop-dir.sh\")")
install(CODE [[
  if("$ENV{DESTDIR}" STREQUAL "")
    execute_process(COMMAND /bin/sh "${_ede_dl_script}")
  else()
    message(STATUS "DESTDIR is set: skipping the desktop links")
  endif()
]])
add_custom_target(desktop-links
  COMMAND /bin/sh ${CMAKE_CURRENT_SOURCE_DIR}/install-in-desktop-dir.sh
  COMMENT "Installing the default desktop links if ~/Desktop has no .desktop files" VERBATIM)
