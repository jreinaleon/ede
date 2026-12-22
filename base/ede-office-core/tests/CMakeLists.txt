add_executable(test_sheet test_sheet.cpp)
target_link_libraries(test_sheet PRIVATE edesheet)
add_test(NAME sheet COMMAND test_sheet)

add_executable(test_markdown test_markdown.cpp)
target_link_libraries(test_markdown PRIVATE edemark)
add_test(NAME markdown COMMAND test_markdown)
# the test compares the untranslated messages
set_tests_properties(sheet markdown PROPERTIES ENVIRONMENT "LC_ALL=C.UTF-8;LANGUAGE=")

# preview window to look at the result by hand (tests/demo/report.md); it is not installed
ede_program(mdview KIND fltk NOINSTALL SOURCES mdview.cpp LIBS edemark)
# it runs from the build folder: find the patched FLTK there too
set_target_properties(mdview PROPERTIES BUILD_RPATH "${EDE_CORE_PREFIX}/lib")
