# ede-crasher (mirrors ede-bug-tools/ede-crasher/Jamfile)
set(_src ede-crasher.cpp GdbOutput.cpp CrashDialog.cpp)
ede_program(ede-crasher SOURCES ${_src})
ede_translation_strings(${_src})
