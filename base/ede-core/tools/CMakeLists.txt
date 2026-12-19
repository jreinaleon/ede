# edelib tools (mirrors tools/Jamfile and its subdirectories)

# Scripts installed as they are
install(PROGRAMS edelib-catchsegv edelib-mk-indextheme edelib-convert-icontheme DESTINATION bin)

# ede-db-build makes the package configuration database from data/*.sql;
# ede.db is installed to PREFIX/share/ede (read only; see edelib/Db.h)
add_executable(ede-db-build db/ede-db-build.cpp)
target_link_libraries(ede-db-build PRIVATE edelib)
add_custom_command(OUTPUT ${PROJECT_BINARY_DIR}/ede.db
  COMMAND ede-db-build ${PROJECT_BINARY_DIR}/ede.db ${PROJECT_SOURCE_DIR}/data/defaults.sql
  DEPENDS ede-db-build ${PROJECT_SOURCE_DIR}/data/defaults.sql
  COMMENT "Making the package database ede.db")
add_custom_target(ede-db ALL DEPENDS ${PROJECT_BINARY_DIR}/ede.db)
add_executable(ede-compositor-apply db/ede-compositor-apply.cpp)
target_link_libraries(ede-compositor-apply PRIVATE edelib)
install(TARGETS ede-db-build ede-compositor-apply RUNTIME DESTINATION bin)
install(FILES ${PROJECT_BINARY_DIR}/ede.db DESTINATION share/ede)
