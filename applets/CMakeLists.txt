# panel applets (mirrors ede-panel/applets/*/Jamfile). The "demo" applet is not built, as in Jam.
set(_dbus "")
if(TARGET ede_edelib_dbus)
  set(_dbus ede_edelib_dbus)
endif()
ede_panel_applet(clock SOURCES clock/Clock.cpp)
ede_panel_applet(cpu_monitor SOURCES cpu-monitor/CpuMonitor.cpp LIBS ${KSTAT_LIBS})
ede_panel_applet(mem_monitor SOURCES mem-monitor/MemMonitor.cpp)
ede_panel_applet(battery_monitor SOURCES battery-monitor/BatteryMonitor.cpp LIBS ${_dbus})
ede_panel_applet(keyboard_layout SOURCES keyboard-layout/KeyLayout.cpp)
ede_panel_applet(quick_launch SOURCES quick-launch/QuickLaunch.cpp)
ede_panel_applet(start_menu SOURCES start-menu/StartMenu.cpp start-menu/XdgMenuReader.cpp
                                    start-menu/DesktopEntry.cpp start-menu/MenuRules.cpp)
ede_panel_applet(system_tray SOURCES system-tray/Tray.cpp system-tray/StatusNotifier.cpp LIBS ${_dbus})
# Wayland protocol code for the taskbar (window list) and the pager (workspaces)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED wayland-client)

# ede_wayland_protocol(<target> <xml>): generates the client code of <xml> into <target>
function(ede_wayland_protocol tgt xml)
  get_filename_component(_name ${xml} NAME_WE)
  set(_gen ${CMAKE_CURRENT_BINARY_DIR}/${tgt}-protocols)
  set(_h ${_gen}/${_name}-client-protocol.h)
  set(_c ${_gen}/${_name}-protocol.c)
  add_custom_command(
    OUTPUT ${_h} ${_c}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${_gen}
    COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${_h}
    COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${_c}
    DEPENDS ${xml}
    COMMENT "Generating the ${_name} protocol code")
  target_sources(${tgt} PRIVATE ${_h} ${_c})
  target_include_directories(${tgt} PRIVATE ${_gen} ${WAYLAND_CLIENT_INCLUDE_DIRS})
  target_link_libraries(${tgt} PRIVATE ${WAYLAND_CLIENT_LDFLAGS})
endfunction()

ede_panel_applet(taskbar SOURCES taskbar/TaskButton.cpp taskbar/Taskbar.cpp taskbar/WaylandToplevels.cpp)
ede_wayland_protocol(taskbar ${CMAKE_CURRENT_SOURCE_DIR}/taskbar/protocols/wlr-foreign-toplevel-management-unstable-v1.xml)

ede_panel_applet(pager SOURCES pager/Pager.cpp pager/PagerButton.cpp pager/WaylandWorkspaces.cpp)
ede_wayland_protocol(pager ${CMAKE_CURRENT_SOURCE_DIR}/pager/protocols/ext-workspace-v1.xml)

ede_panel_applet(volume SOURCES volume/Volume.cpp)
