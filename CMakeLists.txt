# ede-keyboard-conf (mirrors ede-keyboard-conf/Jamfile)
set(_src ede-keyboard-conf.cpp)
ede_program(ede-keyboard-conf SOURCES ${_src} LIBS ${XKB_LIBS})
ede_translation_strings(${_src})
