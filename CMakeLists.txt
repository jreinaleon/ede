# EDE: every component (ede-*/, ede-applet-*/) builds on its own against an installed
# ede-core (edelib, repository ede-core) and, for applets, the ede-panel SDK. This file only
# builds them all together; the components will become one repository each.
cmake_minimum_required(VERSION 3.20)
project(EDE VERSION 3.0.0 LANGUAGES C CXX)

find_package(ede-core 3.0 REQUIRED)

set(EDE_COMPONENTS
  ede-data ede-session
  ede-about ede-appearance ede-autostart ede-bug-tools ede-calc ede-conf ede-desktop
  ede-desktop-conf ede-dialog ede-help ede-image-view ede-keyboard-conf ede-launch
  ede-notify-daemon ede-preferred-applications ede-screen-lock ede-screensaver-conf
  ede-shutdown ede-timedate ede-tip
  ede-panel
  ede-applet-battery-monitor ede-applet-clock ede-applet-cpu-monitor
  ede-applet-keyboard-layout ede-applet-mem-monitor ede-applet-pager ede-applet-quick-launch
  ede-applet-start-menu ede-applet-system-tray ede-applet-taskbar ede-applet-volume)

foreach(_c IN LISTS EDE_COMPONENTS)
  add_subdirectory(${_c})
endforeach()

add_subdirectory(doc)
add_subdirectory(tools)

message(STATUS "EDE ${PROJECT_VERSION} on ede-core ${EDE_CORE_VERSION} (${EDE_CORE_PREFIX})")
