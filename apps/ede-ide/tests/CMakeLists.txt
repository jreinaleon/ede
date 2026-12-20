add_test(NAME version COMMAND ede-glimmer --version)
set_tests_properties(version PROPERTIES
  PASS_REGULAR_EXPRESSION "ede-glimmer ${PROJECT_VERSION}")

add_executable(test_core test_core.cpp)
target_link_libraries(test_core PRIVATE glimmer_core)
add_test(NAME core COMMAND test_core)
set_tests_properties(core PROPERTIES
  ENVIRONMENT "EDE_GLIMMER_TEST_LANG_DIR=${CMAKE_SOURCE_DIR}/data/languages")
