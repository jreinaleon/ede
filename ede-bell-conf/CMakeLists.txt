# ede-bell-conf (mirrors ede-bell-conf/Jamfile)
set(_src ede-bell-conf.cpp)
ede_program(ede-bell-conf SOURCES ${_src})
ede_translation_strings(${_src})
