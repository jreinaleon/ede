# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later

cmake_minimum_required(VERSION 3.20)
project(ede-applet-weather VERSION 2.99.0 LANGUAGES C CXX)

# Standalone: against an installed ede-panel-sdk. Inside a bigger tree the rules are already loaded.
if(NOT COMMAND ede_panel_applet)
  find_package(ede-panel-sdk REQUIRED)
endif()
find_package(nlohmann_json 3.9 REQUIRED)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# the settings, the requests and the reading of the answers (tested by itself)
add_library(ede-weather-core STATIC Forecast.cpp)
set_target_properties(ede-weather-core PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(ede-weather-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ede-weather-core PUBLIC ede::edelib_gui PRIVATE nlohmann_json::nlohmann_json)
target_compile_options(ede-weather-core PRIVATE -Wall -Wextra)

ede_panel_applet(weather SOURCES Weather.cpp LIBS ede-weather-core POTFILES ede-weather.cpp)
target_compile_options(weather PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)

# the dialog of the place and the units; its texts are in the domain of the applet
ede_program(ede-weather SOURCES ede-weather.cpp LIBS ede-weather-core
  DEFINITIONS "EDE_TEXT_DOMAIN=\"ede-applet-weather\"")
target_compile_options(ede-weather PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
install(FILES ede-weather.desktop DESTINATION ${EDE_APPLICATIONS_DIR})

include(CTest)
if(BUILD_TESTING)
  add_executable(forecast_test tests/forecast_test.cpp)
  target_link_libraries(forecast_test PRIVATE ede-weather-core)
  target_compile_options(forecast_test PRIVATE -Wall -Wextra -UNDEBUG)
  add_test(NAME weather-forecast COMMAND forecast_test)
  set_tests_properties(weather-forecast PROPERTIES TIMEOUT 60)
endif()
