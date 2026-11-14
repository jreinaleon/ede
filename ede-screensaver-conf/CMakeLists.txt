# ede-screensaver-conf (mirrors ede-screensaver-conf/Jamfile)
set(_src ede-screensaver-conf.cpp XScreenSaver.cpp)
ede_program(ede-screensaver-conf SOURCES ${_src})
ede_translation_strings(${_src})
