# ede-screensaver-conf: idle settings of the session (ede-idle.conf, used by ede-idle)
set(_src ede-screensaver-conf.cpp)
ede_program(ede-screensaver-conf SOURCES ${_src})
ede_translation_strings(${_src})
