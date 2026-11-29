# ede-launch (mirrors ede-launch/Jamfile)
set(_src ede-launch.cpp StartupNotify.cpp)
set(_libs "")
if(TARGET ede_startup_notification)
  set(_libs ede_startup_notification)
endif()
ede_program(ede-launch SOURCES ${_src} LIBS ${_libs})
ede_translation_strings(${_src})

# Default preferred applications, overridden by the user configuration
install(FILES ede-launch.conf DESTINATION ${EDE_CONFIG_DIR})
