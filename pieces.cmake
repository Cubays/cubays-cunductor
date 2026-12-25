# cunductor_piece(<name> [STATIC_CRT] SOURCES ... [LINK ...] [TEST ...])
#
# One piece = one static library cunductor_<name>. Only <piece>/include is visible to what links it; <piece>/src is private.
# TEST: the piece's offline test, cunductor-<name>-test. It may include the piece's own src/, runs after every build of it
# and a failed check fails the build of the mod.
# STATIC_CRT: for code that goes into cunductor-mcp.exe, which must run without a Visual C++ runtime installed. The DLL uses
# Cubase's dynamic runtime, so a library both need is built once for each.

function(cunductor_settings target crt)
  file(READ "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/mod.json" manifest)
  string(JSON version GET "${manifest}" version)
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "${crt}")
  target_compile_definitions(${target} PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _ITERATOR_DEBUG_LEVEL=0
    _WIN32_WINNT=0x0A00 WINVER=0x0A00 _CRT_SECURE_NO_WARNINGS CUNDUCTOR_VERSION="${version}")
  target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive- /Z7 /d1trimfile:${CMAKE_CURRENT_FUNCTION_LIST_DIR}/)
endfunction()

function(cunductor_piece name)
  cmake_parse_arguments(P "STATIC_CRT" "" "SOURCES;LINK;TEST" ${ARGN})
  set(crt "MultiThreadedDLL")
  if(P_STATIC_CRT)
    set(crt "MultiThreaded")
  endif()
  set(lib cunductor_${name})
  add_library(${lib} STATIC ${P_SOURCES})
  cunductor_settings(${lib} "${crt}")
  target_include_directories(${lib} PUBLIC include PRIVATE src)
  target_link_libraries(${lib} PUBLIC ${P_LINK})

  if(P_TEST)
    set(test cunductor-${name}-test)
    add_executable(${test} ${P_TEST})
    cunductor_settings(${test} "${crt}")
    target_include_directories(${test} PRIVATE src)
    target_link_libraries(${test} PRIVATE ${lib})
    add_custom_command(TARGET ${test} POST_BUILD COMMAND ${test} COMMENT "Running ${test}")
    set_property(GLOBAL APPEND PROPERTY CUNDUCTOR_TESTS ${test})
  endif()
endfunction()
