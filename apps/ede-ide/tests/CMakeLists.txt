add_test(NAME version COMMAND ede-ide --version)
set_tests_properties(version PROPERTIES
  PASS_REGULAR_EXPRESSION "^ede-ide ${EDE_IDE_PROGRAM_VERSION}\n$")

add_executable(test_core test_core.cpp)
target_link_libraries(test_core PRIVATE glimmer_core)
add_test(NAME core COMMAND test_core)
set_tests_properties(core PROPERTIES
  ENVIRONMENT "EDE_IDE_TEST_LANG_DIR=${PROJECT_SOURCE_DIR}/data/languages")
