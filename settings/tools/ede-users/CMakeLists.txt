cmake_minimum_required(VERSION 3.20)
project(ede-users VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-core. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_program)
  find_package(ede-core REQUIRED)
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wno-missing-field-initializers)
add_compile_definitions(_GNU_SOURCE)

# the password hash that goes to /etc/shadow
find_library(EDE_CRYPT_LIBRARY crypt REQUIRED)

# accountsservice: what it says and what it is asked to do, with no window (tested by itself)
add_library(ede-users-core STATIC core/model.cpp core/client.cpp)
target_include_directories(ede-users-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(ede-users-core PUBLIC ede::edelib_dbus ${EDE_CRYPT_LIBRARY})

ede_program(ede-users SOURCES ede-users.cpp dialogs.cpp LIBS ede-users-core)
ede_translation_strings(ede-users.cpp dialogs.cpp)
ede_translations(DOMAIN ede-users DIR locale)
install(FILES ede-users.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(test_users_model tests/test_model.cpp)
  target_link_libraries(test_users_model PRIVATE ede-users-core)
  add_test(NAME users-model COMMAND test_users_model)
  set_tests_properties(users-model PROPERTIES TIMEOUT 120)
  # against a real accountsservice: it needs root and adds an account, and is skipped otherwise
  add_executable(test_users_accounts tests/test_accounts.cpp)
  target_link_libraries(test_users_accounts PRIVATE ede-users-core)
  add_test(NAME users-accounts COMMAND test_users_accounts)
  set_tests_properties(users-accounts PROPERTIES TIMEOUT 600 SKIP_RETURN_CODE 77)
endif()
