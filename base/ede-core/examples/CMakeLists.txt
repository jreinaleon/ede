# edelib example programs (mirrors examples/Jamfile; they are built but never installed)

# Examples that need the GUI library
if(TARGET edelib_gui)
  foreach(_e egroup egroup2 icon_chooser font_chooser dirwatch
             menu)
    add_executable(${_e} ${_e}.cpp)
    target_compile_options(${_e} PRIVATE ${FLTK_CXXFLAGS_LIST})
    target_link_libraries(${_e} PRIVATE edelib_gui)
  endforeach()
endif()

# Command line examples that only need the core library
foreach(_e elinks efile)
  add_executable(${_e} ${_e}.cpp)
  target_link_libraries(${_e} PRIVATE edelib)
endforeach()
