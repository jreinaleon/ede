# panel applets (mirrors ede-panel/applets/*/Jamfile). The "demo" applet is not built, as in Jam.
set(_dbus "")
if(TARGET ede_edelib_dbus)
  set(_dbus ede_edelib_dbus)
endif()
ede_panel_applet(clock SOURCES clock/Clock.cpp)
ede_panel_applet(cpu_monitor SOURCES cpu-monitor/CpuMonitor.cpp LIBS ${KSTAT_LIBS})
ede_panel_applet(mem_monitor SOURCES mem-monitor/MemMonitor.cpp)
ede_panel_applet(battery_monitor SOURCES battery-monitor/BatteryMonitor.cpp LIBS ${_dbus})
ede_panel_applet(keyboard_layout SOURCES keyboard-layout/KeyLayout.cpp LIBS ${XKB_LIBS})
ede_panel_applet(quick_launch SOURCES quick-launch/QuickLaunch.cpp)
ede_panel_applet(start_menu SOURCES start-menu/StartMenu.cpp start-menu/XdgMenuReader.cpp
                                    start-menu/DesktopEntry.cpp start-menu/MenuRules.cpp)
ede_panel_applet(system_tray SOURCES system-tray/Tray.cpp system-tray/StatusNotifier.cpp LIBS ${_dbus})
# The taskbar follows the Wayland compositor's window list (wlr-foreign-toplevel-management) when
# wayland-scanner and wayland-client are available; otherwise it only uses EWMH (X11).
find_program(WAYLAND_SCANNER wayland-scanner)
pkg_check_modules(WAYLAND_CLIENT wayland-client)
set(_taskbar_src taskbar/TaskButton.cpp taskbar/Taskbar.cpp taskbar/WaylandToplevels.cpp)
if(WAYLAND_SCANNER AND WAYLAND_CLIENT_FOUND)
  set(_proto ${CMAKE_CURRENT_SOURCE_DIR}/taskbar/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)
  set(_gen ${CMAKE_CURRENT_BINARY_DIR}/taskbar-protocols)
  set(_proto_h ${_gen}/wlr-foreign-toplevel-management-unstable-v1-client-protocol.h)
  set(_proto_c ${_gen}/wlr-foreign-toplevel-management-unstable-v1-protocol.c)
  add_custom_command(
    OUTPUT ${_proto_h} ${_proto_c}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
    COMMAND ${WAYLAND_SCANNER} client-header ${_proto} ${_proto_h}
    COMMAND ${WAYLAND_SCANNER} private-code ${_proto} ${_proto_c}
    DEPENDS ${_proto}
    COMMENT "Generating the wlr-foreign-toplevel-management protocol code")
  ede_panel_applet(taskbar SOURCES ${_taskbar_src} ${_proto_c} ${_proto_h} LIBS ${WAYLAND_CLIENT_LDFLAGS})
  target_include_directories(taskbar PRIVATE ${_gen} ${WAYLAND_CLIENT_INCLUDE_DIRS})
  target_compile_definitions(taskbar PRIVATE EDE_HAVE_FOREIGN_TOPLEVEL)
  message(STATUS "Taskbar: Wayland window list (wlr-foreign-toplevel-management) enabled")
else()
  ede_panel_applet(taskbar SOURCES ${_taskbar_src})
  message(STATUS "Taskbar: wayland-scanner or wayland-client not found, EWMH only")
endif()
# The pager takes the compositor's workspaces from ext-workspace-v1 when it can (Wayland)
set(_pager_src pager/Pager.cpp pager/PagerButton.cpp pager/WaylandWorkspaces.cpp)
if(WAYLAND_SCANNER AND WAYLAND_CLIENT_FOUND)
  set(_wproto ${CMAKE_CURRENT_SOURCE_DIR}/pager/protocols/ext-workspace-v1.xml)
  set(_wgen ${CMAKE_CURRENT_BINARY_DIR}/pager-protocols)
  set(_wproto_h ${_wgen}/ext-workspace-v1-client-protocol.h)
  set(_wproto_c ${_wgen}/ext-workspace-v1-protocol.c)
  add_custom_command(
    OUTPUT ${_wproto_h} ${_wproto_c}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_wgen}
    COMMAND ${WAYLAND_SCANNER} client-header ${_wproto} ${_wproto_h}
    COMMAND ${WAYLAND_SCANNER} private-code ${_wproto} ${_wproto_c}
    DEPENDS ${_wproto}
    COMMENT "Generating the ext-workspace-v1 protocol code")
  ede_panel_applet(pager SOURCES ${_pager_src} ${_wproto_c} ${_wproto_h} LIBS ${WAYLAND_CLIENT_LDFLAGS})
  target_include_directories(pager PRIVATE ${_wgen} ${WAYLAND_CLIENT_INCLUDE_DIRS})
  target_compile_definitions(pager PRIVATE EDE_HAVE_EXT_WORKSPACE)
else()
  ede_panel_applet(pager SOURCES ${_pager_src})
endif()
ede_panel_applet(volume SOURCES volume/Volume.cpp)
