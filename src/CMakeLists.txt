add_executable(ede-glimmer
  main.cpp
  EditorWidget.cpp
  EditorWindow.cpp
)
target_include_directories(ede-glimmer PRIVATE "${CMAKE_BINARY_DIR}")
target_link_libraries(ede-glimmer PRIVATE glimmer_fltk)
if(HAVE_EDELIB)
  target_link_libraries(ede-glimmer PRIVATE glimmer_edelib)
endif()
target_compile_options(ede-glimmer PRIVATE -Wall -Wextra)

install(TARGETS ede-glimmer RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
