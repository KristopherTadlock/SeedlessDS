# The touch controls, the editor and the presets without a display.
add_executable(seedless_play_test play.cpp)
target_link_libraries(seedless_play_test PRIVATE seedless_parts seedless_ui seedless_play seedless_fake_app)
seedless_target(seedless_play_test)
foreach(language en zh)
    add_test(NAME play-${language} COMMAND seedless_play_test "${CMAKE_CURRENT_BINARY_DIR}/play-${language}")
    set_tests_properties(play-${language} PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;LC_ALL=;LC_MESSAGES=;LANG=${language}.UTF-8")
endforeach()

# for run_play.py
add_library(seedless_fake_touch MODULE fake_touch.c)
target_compile_definitions(seedless_fake_touch PRIVATE _GNU_SOURCE)
target_link_libraries(seedless_fake_touch PRIVATE PkgConfig::SDL2)
set_target_properties(seedless_fake_touch PROPERTIES PREFIX "" OUTPUT_NAME fake_touch)
