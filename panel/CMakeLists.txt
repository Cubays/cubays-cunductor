cmake_minimum_required(VERSION 3.21)
project(cunductor-panel LANGUAGES CXX)

# The `panel` piece of Cunductor: the tab and the window with the rounds of the AI clients, and whether they may change anything.
# Used through add_subdirectory by mods/cunductor, or on its own:
#   cmake -S . -B build -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build
if(NOT CUBAYS_ROOT)
  set(CUBAYS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../Cubays" CACHE PATH "Cubays platform checkout")
endif()
include("${CUBAYS_ROOT}/cmake/CubaysMod.cmake")

# The ABI settings cubays_add_mod gives a mod DLL: this library is linked into one.
function(cunductor_panel_settings target)
  set_target_properties(${target} PROPERTIES
    CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON
    MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
  target_compile_definitions(${target} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _ITERATOR_DEBUG_LEVEL=0
    _WIN32_WINNT=0x0A00 WINVER=0x0A00)
  target_compile_options(${target} PRIVATE /utf-8 /W4 /permissive- /Z7 /d1trimfile:${CMAKE_CURRENT_FUNCTION_LIST_DIR}/)
endfunction()

if(NOT TARGET cunductor_words)
  add_subdirectory(../words words)
endif()

# Text, states and layout: only the plain types of the SDK header, no host call, no Windows.
add_library(cunductor-panel-logic STATIC src/text.cpp src/content.cpp src/head.cpp src/list.cpp src/opened.cpp)
target_include_directories(cunductor-panel-logic PUBLIC include)
target_link_libraries(cunductor-panel-logic PUBLIC cubays_sdk cunductor_words)
cunductor_panel_settings(cunductor-panel-logic)

add_library(cunductor-panel STATIC src/paint.cpp src/view.cpp src/tab.cpp src/window.cpp)
target_include_directories(cunductor-panel PUBLIC include)
target_link_libraries(cunductor-panel PUBLIC cubays_sdk PRIVATE cunductor-panel-logic user32)
cunductor_panel_settings(cunductor-panel)

# Runs after every build; a failed check fails the build.
add_executable(cunductor-panel-selftest tests/panel_selftest.cpp tests/head_test.cpp tests/language_test.cpp tests/list_test.cpp tests/opened_test.cpp)
target_include_directories(cunductor-panel-selftest PRIVATE src)
target_link_libraries(cunductor-panel-selftest PRIVATE cunductor-panel-logic)
cunductor_panel_settings(cunductor-panel-selftest)
add_custom_command(TARGET cunductor-panel-selftest POST_BUILD
  COMMAND cunductor-panel-selftest COMMENT "Running cunductor-panel-selftest")
add_dependencies(cunductor-panel cunductor-panel-selftest)

add_executable(cunductor-panel-tab-test tests/tab_test.cpp)
target_include_directories(cunductor-panel-tab-test PRIVATE src)
target_link_libraries(cunductor-panel-tab-test PRIVATE cunductor-panel cunductor-panel-logic)
cunductor_panel_settings(cunductor-panel-tab-test)
add_custom_command(TARGET cunductor-panel-tab-test POST_BUILD
  COMMAND cunductor-panel-tab-test COMMENT "Running cunductor-panel-tab-test")
set_property(GLOBAL APPEND PROPERTY CUNDUCTOR_TESTS cunductor-panel-tab-test)
