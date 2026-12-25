set(sources src/json.cpp src/frame.cpp src/messages.cpp src/context_message.cpp src/audio_file.cpp)
cunductor_piece(wire SOURCES ${sources} TEST tests/wire_test.cpp)
cunductor_piece(wire_static STATIC_CRT SOURCES ${sources})
