cunductor_piece(host
  SOURCES src/host.cpp src/context.cpp src/project.cpp src/plugin.cpp src/plugins_api.cpp src/tracks.cpp src/selection.cpp src/session_ids.cpp
          src/text.cpp src/parameter.cpp src/text_value.cpp src/settings.cpp src/later.cpp src/song.cpp src/song_track.cpp src/song_part.cpp src/audio_event.cpp src/audio_process.cpp src/track_version.cpp src/mixer.cpp
          src/chain.cpp src/modulation.cpp src/quick_control.cpp src/routing.cpp src/plugin_state.cpp src/color.cpp src/unseen.cpp src/kept_part.cpp src/came_back.cpp src/part_numbers.cpp src/active_project.cpp
          src/song_api.cpp src/transport.cpp src/tempo.cpp src/signatures.cpp src/chords.cpp src/arranger.cpp src/marker_write.cpp src/global_api.cpp src/song_jobs.cpp src/mixdown.cpp src/render_folder.cpp src/edit_history.cpp src/command.cpp
          src/controllers.cpp src/expression.cpp src/automation.cpp src/insert_order.cpp src/strip.cpp src/sampler.cpp src/side_chain.cpp src/midi_out.cpp src/meters.cpp src/view.cpp src/language.cpp src/what_changed.cpp src/own_change.cpp src/pointing.cpp src/markers.cpp src/bars.cpp src/marks.cpp src/pattern.cpp
  LINK cubays_sdk cunductor_words
  TEST tests/host_test.cpp tests/song_test.cpp tests/audio_test.cpp tests/bars_test.cpp tests/chain_test.cpp tests/active_project_test.cpp tests/what_changed_test.cpp tests/pointing_test.cpp tests/expression_test.cpp tests/marks_test.cpp tests/command_test.cpp tests/pattern_test.cpp tests/modulation_test.cpp)

# A made-up Cubase behind this piece, for the tests of the ones that use it.
add_library(cunductor-host-fake STATIC tests/fake_cubase.cpp tests/fake_arrange.cpp tests/fake_pieces.cpp tests/fake_audio.cpp tests/fake_process.cpp tests/fake_expression.cpp tests/fake_places.cpp tests/fake_mixer.cpp tests/fake_chain.cpp tests/fake_plugins.cpp tests/fake_strip.cpp tests/fake_modulation.cpp tests/fake_quick_controls.cpp tests/fake_sampler.cpp tests/fake_song.cpp tests/fake_mixdown.cpp tests/fake_automation.cpp tests/fake_view.cpp tests/fake_history.cpp tests/fake_pointing.cpp tests/fake_global.cpp tests/fake_time.cpp tests/fake_marks.cpp tests/fake_commands.cpp tests/fake_pattern.cpp tests/fake_meters.cpp)
cunductor_settings(cunductor-host-fake "MultiThreadedDLL")
target_include_directories(cunductor-host-fake PUBLIC tests/include PRIVATE src)
target_link_libraries(cunductor-host-fake PUBLIC cunductor_host)
target_link_libraries(cunductor-host-test PRIVATE cunductor-host-fake)
