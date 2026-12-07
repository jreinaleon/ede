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
  "${CMAKE_CURRENT_SOURCE_DIR}/core" "${CMAKE_BINARY_DIR}")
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

add_executable(ede-glimmer main.cpp)
target_link_libraries(ede-glimmer PRIVATE glimmer_ui)
target_compile_options(ede-glimmer PRIVATE -Wall -Wextra)

install(TARGETS ede-glimmer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
