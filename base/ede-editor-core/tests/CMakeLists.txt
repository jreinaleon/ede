add_executable(test_editor test_editor.cpp)
target_link_libraries(test_editor PRIVATE ede_editor)
# the test programs of a build tree must find the FLTK of the prefix
if(EDE_CORE_PREFIX)
  set_target_properties(test_editor PROPERTIES BUILD_RPATH "${EDE_CORE_PREFIX}/lib")
endif()
add_test(NAME editor COMMAND test_editor)
