# ede-bug-report (mirrors ede-bug-tools/ede-bug-report/Jamfile)
set(_xr ${CMAKE_CURRENT_SOURCE_DIR}/xmlrpc-c)
set(_xr_includes ${PROJECT_SOURCE_DIR} ${_xr} ${_xr}/include ${_xr}/deps/util/include
                 ${_xr}/deps/expat/xmlparse ${_xr}/deps/expat/xmltok)

set(_src ede-bug-report.cpp)
set(_have_curl OFF)
if(CURL_CFLAGS_LIST OR CURL_LIBS_LIST)
  set(_have_curl ON)
  list(APPEND _src Bugzilla.cpp BugzillaSender.cpp PulseProgress.cpp)
endif()

set(_libs "")
if(_have_curl)
  # ede_xmlrpc_lib(<name> <subdirectory of xmlrpc-c> <sources>...): static C library of the bundled xmlrpc-c
  function(ede_xmlrpc_lib name subdir)
    set(_files ${ARGN})
    list(TRANSFORM _files PREPEND ${_xr}/${subdir}/)
    add_library(${name} STATIC ${_files})
    target_include_directories(${name} PRIVATE ${_xr_includes})
    target_compile_definitions(${name} PRIVATE HAVE_CONFIG_H)
  endfunction()

  ede_xmlrpc_lib(xmlrpc_local src
    double.c parse_value.c resource.c trace.c version.c xmlrpc_data.c xmlrpc_datetime.c xmlrpc_string.c
    xmlrpc_array.c xmlrpc_struct.c xmlrpc_build.c xmlrpc_decompose.c xmlrpc_parse.c xmlrpc_serialize.c
    xmlrpc_base64.c xmlrpc_authcookie.c xmlrpc_client.c xmlrpc_client_global.c xmlrpc_expat.c
    xmlrpc_server_info.c)
  target_compile_definitions(xmlrpc_local PRIVATE MUST_BUILD_CURL_CLIENT)

  ede_xmlrpc_lib(xmlrpc_obj_local deps/util casprintf.c cmdline_parser.c getoptx.c string_parser.c stripcaseeq.c)
  ede_xmlrpc_lib(xmlrpc_util_local deps/libutil asprintf.c error.c make_printable.c memblock.c select.c
                 sleep.c time.c utf8.c)
  ede_xmlrpc_lib(xmlparse_local deps/expat/xmlparse xmlparse.c)
  ede_xmlrpc_lib(xmltok_local deps/expat/xmltok xmltok.c xmlrole.c)
  ede_xmlrpc_lib(curl_transport_local deps/curl-transport xmlrpc_curl_transport.c curltransaction.c
                 curlmulti.c lock_pthread.c)
  target_compile_options(curl_transport_local PRIVATE ${CURL_CFLAGS_LIST})

  # Same order as in the Jamfile: later libraries satisfy the symbols of the earlier ones
  set(_libs xmlrpc_local curl_transport_local xmlrpc_util_local xmlrpc_obj_local xmlparse_local xmltok_local
            ${CURL_LIBS_LIST} Threads::Threads)
endif()

ede_program(ede-bug-report SOURCES ${_src} LIBS ${_libs})
target_include_directories(ede-bug-report PRIVATE ${_xr_includes})
target_compile_options(ede-bug-report PRIVATE -Wno-long-long ${CURL_CFLAGS_LIST})
ede_translation_strings(${_src})
