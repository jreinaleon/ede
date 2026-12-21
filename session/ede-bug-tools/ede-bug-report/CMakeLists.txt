# ede-bug-report: prepares a bug report and opens it as a new GitHub issue in the browser
set(_src ede-bug-report.cpp)
ede_program(ede-bug-report SOURCES ${_src})
ede_translation_strings(${_src})
ede_translations(DOMAIN ede-bug-report DIR locale)
