# ede-preferred-applications (mirrors ede-preferred-applications/Jamfile)
set(_src ede-preferred-applications.cpp AppChoice.cpp)
ede_program(ede-preferred-applications SOURCES ${_src})
ede_translation_strings(${_src})
