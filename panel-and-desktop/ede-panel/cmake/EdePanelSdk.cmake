# ede-panel SDK: build a panel applet against Applet.h (and AppletHover.h).
#
#   ede_panel_applet(<name> SOURCES <files>... [LIBS <libs>...])
#
# builds <name>.so, loaded by ede-panel from ${EDE_PANEL_APPLETS_DIR}. Applets link only
# edelib (ede::edelib_gui) and FLTK: nothing of the panel itself.

include_guard(GLOBAL)

function(ede_panel_applet name)
  cmake_parse_arguments(A "" "" "SOURCES;LIBS" ${ARGN})
  add_library(${name} MODULE ${A_SOURCES})
  set_target_properties(${name} PROPERTIES PREFIX "" SUFFIX ".so")
  target_compile_definitions(${name} PRIVATE "E_LOG_DOMAIN=\"${name}\"" "EDE_TEXT_DOMAIN=\"${PROJECT_NAME}\"")
  target_include_directories(${name} PRIVATE ${EDE_PANEL_SDK_INCLUDE_DIR})
  target_link_libraries(${name} PRIVATE ${A_LIBS} ede::edelib_gui)
  install(TARGETS ${name} LIBRARY DESTINATION ${EDE_PANEL_APPLETS_DIR})
  # <applet>/locale/<lang>.po; the panel binds the domain "ede-applet-<name>" when it loads it
  ede_translation_strings(${A_SOURCES})
  ede_translations(DOMAIN ${PROJECT_NAME} DIR locale)
endfunction()
