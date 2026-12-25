# Twice: cunductor-mcp.exe links the C runtime in (_static), the rest does not.
foreach(library cunductor_measure cunductor_measure_static)
  add_library(${library} STATIC src/levels.cpp src/stereo.cpp src/fft.cpp src/fft.h src/spectrum.cpp src/onsets.cpp src/octaves.cpp src/match.cpp)
  target_include_directories(${library} PUBLIC include PRIVATE src)
  cunductor_tap_defaults(${library})
endforeach()
set_target_properties(cunductor_measure_static PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded")
