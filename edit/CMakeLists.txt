# The `edit` piece of Cunductor: tasks, their steps, receipts, put back. No Cubase, no SDK.
# Built through add_subdirectory from mods/cunductor, or on its own:
#   cmake -S mods/cunductor/edit -B <dir> -G Ninja && cmake --build <dir>
cmake_minimum_required(VERSION 3.21)

set(sources src/task_book.cpp src/task_run.cpp src/task_undo.cpp src/task_look.cpp src/param_step.cpp)
set(tests tests/edit_test.cpp tests/param_test.cpp tests/param_back_test.cpp tests/task_test.cpp
          tests/limits_test.cpp tests/putback_test.cpp tests/stop_test.cpp tests/batch_test.cpp tests/history_test.cpp tests/taken_test.cpp tests/example_test.cpp tests/agreed_test.cpp)

if(COMMAND cunductor_piece)   # from mods/cunductor: the settings every piece shares (pieces.cmake)
  cunductor_piece(edit SOURCES ${sources} LINK cunductor_words TEST ${tests})
  return()
endif()

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  project(cunductor-edit LANGUAGES CXX)
  # /Z7 below; CMake's own /Zi would make cl warn (as CubaysMod.cmake explains).
  foreach(cfg DEBUG RELWITHDEBINFO)
    string(REGEX REPLACE "/Z[iI]" "" CMAKE_CXX_FLAGS_${cfg} "${CMAKE_CXX_FLAGS_${cfg}}")
  endforeach()
endif()

add_subdirectory(../words words)
add_library(cunductor_edit STATIC ${sources})
target_link_libraries(cunductor_edit PUBLIC cunductor_words)
target_include_directories(cunductor_edit PUBLIC include PRIVATE src)

add_executable(cunductor-edit-test ${tests})
target_link_libraries(cunductor-edit-test PRIVATE cunductor_edit)
add_custom_command(TARGET cunductor-edit-test POST_BUILD COMMAND cunductor-edit-test COMMENT "Running cunductor-edit-test")

foreach(target cunductor_edit cunductor-edit-test)
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")   # same CRT as the mod and Cubase
  target_compile_definitions(${target} PRIVATE NOMINMAX _ITERATOR_DEBUG_LEVEL=0)
  target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive- /Z7 /d1trimfile:${CMAKE_CURRENT_LIST_DIR}/)
endforeach()
