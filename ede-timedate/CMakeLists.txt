# ede-timedate (mirrors ede-timedate/Jamfile)
set(_src ede-timedate.cpp EDE_Calendar.cpp)
ede_program(ede-timedate SOURCES ${_src})
ede_translation_strings(${_src})
