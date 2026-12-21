# Core: text logic without windows (tested by tests/).
add_library(glimmer_core STATIC
  core/BuildCommand.cpp
  core/FileText.cpp
  core/Highlighter.cpp
  core/IniFile.cpp
  core/InsertText.cpp
  core/Language.cpp
  core/Paths.cpp
  core/Regex.cpp
  core/RegexConvert.cpp
  core/Search.cpp
  core/TextOps.cpp
  core/Xml.cpp
)
target_include_directories(glimmer_core PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/core" "${PROJECT_BINARY_DIR}")
target_link_libraries(glimmer_core PUBLIC glimmer_fltk)
if(HAVE_PCRE2)
  target_link_libraries(glimmer_core PUBLIC glimmer_pcre2)
endif()
target_compile_options(glimmer_core PRIVATE -Wall -Wextra)

# User interface.
add_library(glimmer_ui STATIC
  ui/App.cpp
  ui/Dialogs.cpp
  ui/Document.cpp
  ui/EdeIntegration.cpp
  ui/EditorWidget.cpp
  ui/EditorWindow.cpp
  ui/EditorWindowEdit.cpp
  ui/EditorWindowTools.cpp
  ui/FindBar.cpp
  ui/OutputPanel.cpp
  ui/Printer.cpp
  ui/Process.cpp
  ui/Scripts.cpp
  ui/Settings.cpp
  ui/Theme.cpp
)
target_include_directories(glimmer_ui PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/ui")
target_link_libraries(glimmer_ui PUBLIC glimmer_core)
if(HAVE_EDELIB)
  target_link_libraries(glimmer_ui PUBLIC glimmer_edelib)
endif()
target_compile_options(glimmer_ui PRIVATE -Wall -Wextra)

add_executable(ede-ide main.cpp)
target_link_libraries(ede-ide PRIVATE glimmer_ui)
target_compile_options(ede-ide PRIVATE -Wall -Wextra)

install(TARGETS ede-ide RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Translations (locale/*.po). Without ede-core there is no ede_translations(): msgfmt is run here.
target_compile_definitions(ede-ide PRIVATE EDE_IDE_LOCALE_DIR="${CMAKE_INSTALL_FULL_LOCALEDIR}")
file(GLOB _po_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/locale/*.po")
find_program(EDE_IDE_MSGFMT msgfmt)
if(_po_files AND EDE_IDE_MSGFMT)
  set(_mo_files "")
  foreach(_po IN LISTS _po_files)
    get_filename_component(_lang ${_po} NAME_WE)
    set(_mo ${CMAKE_CURRENT_BINARY_DIR}/locale/${_lang}/ede-ide.mo)
    add_custom_command(OUTPUT ${_mo}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/locale/${_lang}
      COMMAND ${EDE_IDE_MSGFMT} --check-format --check-domain -o ${_mo} ${_po}
      DEPENDS ${_po} VERBATIM)
    list(APPEND _mo_files ${_mo})
    install(FILES ${_mo} DESTINATION ${CMAKE_INSTALL_LOCALEDIR}/${_lang}/LC_MESSAGES)
  endforeach()
  add_custom_target(ede-ide-translations ALL DEPENDS ${_mo_files})
endif()
