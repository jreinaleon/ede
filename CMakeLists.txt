# ede-keyboard-conf: keyboard layout of the labwc session (XKB_DEFAULT_LAYOUT)
set(_src ede-keyboard-conf.cpp)
ede_program(ede-keyboard-conf SOURCES ${_src})
ede_translation_strings(${_src})
