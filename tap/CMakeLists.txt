# Cunductor's listening part. The mod uses the measurements (measure/); a folder that is not there is skipped. Builds on its own or
# through add_subdirectory from the folder above.
cmake_minimum_required(VERSION 3.21)
project(CunductorTap LANGUAGES CXX)

if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "cunductor/tap targets Windows x64 and must be built with MSVC x64.")
endif()
if(NOT CUBAYS_ROOT)
  set(CUBAYS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../Cubays" CACHE PATH "Cubays platform checkout")
endif()

# Debug info is /Z7, as in CubaysMod.cmake.
foreach(cfg DEBUG RELWITHDEBINFO)
  string(REGEX REPLACE "/Z[iI]" "" CMAKE_CXX_FLAGS_${cfg} "${CMAKE_CXX_FLAGS_${cfg}}")
endforeach()

function(cunductor_tap_defaults target)
  set_target_properties(${target} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
  target_compile_definitions(${target} PRIVATE
    UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _ITERATOR_DEBUG_LEVEL=0
    _WIN32_WINNT=0x0A00 WINVER=0x0A00 NTDDI_VERSION=0x0A00000C _CRT_SECURE_NO_WARNINGS)
  target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive- /Z7 /EHsc
    /d1trimfile:${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ /d1trimfile:${CMAKE_CURRENT_BINARY_DIR}/)
  get_target_property(type ${target} TYPE)
  if(NOT type STREQUAL "STATIC_LIBRARY")
    target_link_options(${target} PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:$<TARGET_PDB_FILE_NAME:${target}>)
  endif()
endfunction()

enable_testing()

add_library(cunductor_tap_layout INTERFACE)
target_include_directories(cunductor_tap_layout INTERFACE layout/include)

option(CUNDUCTOR_TAP_TESTS "Build the offline tests" ${PROJECT_IS_TOP_LEVEL})
set(dirs measure plugin reader cli)
if(CUNDUCTOR_TAP_TESTS)
  list(APPEND dirs tests)
endif()
foreach(dir ${dirs})
  if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/${dir}/CMakeLists.txt")
    add_subdirectory(${dir})
  endif()
endforeach()
