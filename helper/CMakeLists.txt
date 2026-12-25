# The program an MCP client starts. It links the C runtime in, so it runs on a computer without one.
file(GLOB tools CONFIGURE_DEPENDS src/tools/*.cpp src/steps/*.cpp)
cunductor_piece(helper STATIC_CRT
  SOURCES src/helper.cpp src/start_way.cpp src/protocol.cpp src/arguments.cpp src/tools.cpp src/instances.cpp src/cubase_link.cpp src/target.cpp src/measured.cpp src/sound_block.cpp ${tools}
  LINK cunductor_wire_static cunductor_measure_static
  TEST tests/helper_test.cpp tests/examples.cpp tests/octaves_test.cpp tests/tool_list.cpp)

add_executable(cunductor-mcp src/main.cpp src/cunductor-mcp.manifest)
cunductor_settings(cunductor-mcp "MultiThreaded")
target_link_libraries(cunductor-mcp PRIVATE cunductor_helper)
target_link_options(cunductor-mcp PRIVATE /DEBUG /OPT:REF /OPT:ICF /PDBALTPATH:$<TARGET_PDB_FILE_NAME:cunductor-mcp>)
# By a client and by hand, without a window on the screen.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_custom_command(TARGET cunductor-mcp POST_BUILD
  COMMAND ${Python3_EXECUTABLE} -I "${CMAKE_CURRENT_SOURCE_DIR}/tests/start_ways.py" $<TARGET_FILE:cunductor-mcp>
  COMMENT "Starting cunductor-mcp" VERBATIM)
