# ede-image-view (mirrors ede-image-view/Jamfile)
set(_src ede-image-view.cpp)
ede_program(ede-image-view SOURCES ${_src})
ede_translation_strings(${_src})
