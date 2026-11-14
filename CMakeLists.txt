# ede-desktop-conf (mirrors ede-desktop-conf/Jamfile)
set(_src ede-desktop-conf.cpp)
ede_program(ede-desktop-conf SOURCES ${_src})
ede_translation_strings(${_src})
