# ede-about (mirrors ede-about/Jamfile)
set(_src ede-about.cpp)
ede_program(ede-about SOURCES ${_src})
ede_translation_strings(${_src})
