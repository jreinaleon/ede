# ede-dialog (mirrors ede-dialog/Jamfile)
set(_src ede-dialog.cpp)
ede_program(ede-dialog SOURCES ${_src})
ede_translation_strings(${_src})
