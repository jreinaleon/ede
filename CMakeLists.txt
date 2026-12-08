# ede-appearance: colors, widget scheme, font size and icon theme of EDE programs
set(_src ede-appearance.cpp)
ede_program(ede-appearance SOURCES ${_src})
ede_translation_strings(${_src})
