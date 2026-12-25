cmake_minimum_required(VERSION 3.21)
project(cunductor LANGUAGES CXX)

# Standalone build: cmake -S . -B build -G "NMake Makefiles" [-DCUBAYS_ROOT=<path to Cubays>]
if(NOT CUBAYS_ROOT)
  set(CUBAYS_ROOT "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "Folder with cmake/CubaysMod.cmake and sdk/ (this repository)")
endif()
include("${CUBAYS_ROOT}/cmake/CubaysMod.cmake")
include(pieces.cmake)

# The pieces. Each sees only the public include/ folder of the ones it links; a piece that is not there yet is skipped.
foreach(piece words wire link host presets requests edit panel tap compare helper)
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${piece}/CMakeLists.txt")
    add_subdirectory(${piece})
  endif()
endforeach()

cubays_add_mod(cunductor
  SOURCES main/main.cpp
  LIBS cunductor_link cunductor_requests cunductor_host)

# The rules that keep the pieces apart, with every build; a finding stops it.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_target(cunductor-pieces
  COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_LIST_DIR}/tools/check_pieces.py"
  COMMENT "Checking the pieces" VERBATIM)
add_dependencies(cunductor cunductor-pieces)

# The offline tests run whenever they are rebuilt; a failed one stops the build.
get_property(tests GLOBAL PROPERTY CUNDUCTOR_TESTS)
add_dependencies(cunductor ${tests})

# cunductor-mcp.exe ships next to the DLL, and the licence of what the DLL has in it.
if(TARGET cunductor-mcp)
  add_custom_target(cunductor-assets
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:cunductor-mcp> "${CUBAYS_MODS_DIST}/cunductor/"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CUBAYS_MODS_DIST}/cunductor/licenses"
    COMMAND ${CMAKE_COMMAND} -E copy "${CUBAYS_ROOT}/third_party/miniz/LICENSE" "${CUBAYS_MODS_DIST}/cunductor/licenses/miniz-LICENSE.txt")
  add_dependencies(cunductor-assets cunductor-mcp cunductor-stage-prep)
  add_dependencies(cunductor-stage cunductor-assets)
endif()
