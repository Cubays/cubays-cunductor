# The `presets` piece of Cunductor: preset files, the plug-in state made from one, an index to find them. No Cubase, no SDK.
# miniz for the zlib streams in Serum 1's files. Its .c files are compiled as C++: the mod's projects enable no C.
set(miniz "${CUBAYS_ROOT}/third_party/miniz")
set(miniz_sources ${miniz}/miniz.c ${miniz}/miniz_tdef.c ${miniz}/miniz_tinfl.c)
set_source_files_properties(${miniz_sources} PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "$<$<NOT:$<CONFIG:Debug,MinSizeRel>>:/O2>")
add_library(cunductor_miniz STATIC ${miniz_sources})
set_target_properties(cunductor_miniz PROPERTIES CXX_STANDARD 20 MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
target_compile_definitions(cunductor_miniz PRIVATE _ITERATOR_DEBUG_LEVEL=0 PUBLIC MINIZ_NO_ARCHIVE_APIS)
target_compile_options(cunductor_miniz PRIVATE /Z7 /d1trimfile:${CUBAYS_ROOT}/)
target_include_directories(cunductor_miniz SYSTEM PUBLIC ${miniz} third_party_cfg/include)

cunductor_piece(presets
  SOURCES src/preset.cpp src/bounded_json.cpp src/json_match.cpp src/text.cpp src/file_bytes.cpp src/vst2_bank.cpp
          src/vst3_preset.cpp src/vital.cpp src/vital_rules.cpp src/inflate.cpp src/serum1.cpp src/serum2.cpp
          src/index_folders.cpp src/index_scan.cpp src/index_entry.cpp src/index_search.cpp src/index.cpp
  LINK cunductor_wire cunductor_miniz shell32 ole32
  TEST tests/presets_test.cpp tests/vital_test.cpp tests/serum_test.cpp tests/vstpreset_test.cpp tests/compare_test.cpp
       tests/damage_test.cpp tests/index_test.cpp)

# Made-up preset files and states, also for the tests of the piece that uses this one.
add_library(cunductor-presets-made STATIC tests/made.cpp)
cunductor_settings(cunductor-presets-made "MultiThreadedDLL")
target_include_directories(cunductor-presets-made PUBLIC tests/include PRIVATE src)
target_link_libraries(cunductor-presets-made PUBLIC cunductor_presets)
target_link_libraries(cunductor-presets-test PRIVATE cunductor-presets-made)

# Runs over the preset folders of this computer and prints counts and times only; built with the piece, never by a test.
add_executable(cunductor-presets-run tests/library_run.cpp)
cunductor_settings(cunductor-presets-run "MultiThreadedDLL")
target_include_directories(cunductor-presets-run PRIVATE src)
target_link_libraries(cunductor-presets-run PRIVATE cunductor_presets psapi)
