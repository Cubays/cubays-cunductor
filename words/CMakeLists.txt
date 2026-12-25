# The `words` piece: every text he reads on the screen, in the languages Cunductor speaks. Headers only.
add_library(cunductor_words INTERFACE)
target_include_directories(cunductor_words INTERFACE include)

if(COMMAND cunductor_settings)
  add_executable(cunductor-words-test tests/words_test.cpp)
  cunductor_settings(cunductor-words-test "MultiThreadedDLL")
  target_link_libraries(cunductor-words-test PRIVATE cunductor_words)
  add_custom_command(TARGET cunductor-words-test POST_BUILD COMMAND cunductor-words-test COMMENT "Running cunductor-words-test")
  set_property(GLOBAL APPEND PROPERTY CUNDUCTOR_TESTS cunductor-words-test)
endif()
