# The screens of ui/screens with an app and a core that only note what they are
# asked for.
add_executable(seedless_screens_test
    cheats.cpp
    fake_core.cpp
    main.cpp
    screens.cpp
    settings.cpp)
target_link_libraries(seedless_screens_test PRIVATE seedless_parts seedless_ui seedless_fake_app seedless_screens)
seedless_target(seedless_screens_test)
target_include_directories(seedless_screens_test PRIVATE ../ui ../../ui/screens)
foreach(language en zh)
    add_test(NAME screens-${language}
        COMMAND seedless_screens_test "${CMAKE_CURRENT_BINARY_DIR}/screens-${language}" "${ASSETS}/licenses")
    set_tests_properties(screens-${language} PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;TZ=Europe/Berlin;LC_ALL=;LC_MESSAGES=;LANG=${language}.UTF-8")
endforeach()
