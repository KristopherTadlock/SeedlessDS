# RetroAchievements without a server on the network: a test answers rcheevos'
# client itself, or starts fake_server.py on this machine.

# files, pictures and the sound
add_executable(seedless_ra_units units.cpp)
target_link_libraries(seedless_ra_units PRIVATE seedless_parts seedless_ui seedless_fake_app seedless_ra)
seedless_target(seedless_ra_units)
target_include_directories(seedless_ra_units PRIVATE ../ui ../../ra)
add_test(NAME ra-units COMMAND seedless_ra_units "${CMAKE_CURRENT_BINARY_DIR}/units")
set_tests_properties(ra-units PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")

# libcurl's side of ra.h
add_executable(seedless_ra_http http.cpp "${CMAKE_SOURCE_DIR}/ra/http_curl.cpp")
target_link_libraries(seedless_ra_http PRIVATE PkgConfig::CURL)
seedless_target(seedless_ra_http)
target_include_directories(seedless_ra_http PRIVATE ../ui ../../ra)
add_test(NAME ra-http COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/http_test.py"
    $<TARGET_FILE:seedless_ra_http>)

# the account, the game, the pop-ups and the screens
add_executable(seedless_ra_session session.cpp fake_http.cpp)
target_link_libraries(seedless_ra_session PRIVATE seedless_parts seedless_ui seedless_fake_app seedless_ra)
seedless_target(seedless_ra_session)
target_include_directories(seedless_ra_session PRIVATE ../ui ../../ra)
foreach(language en zh)
    add_test(NAME ra-session-${language}
        COMMAND seedless_ra_session "${CMAKE_CURRENT_BINARY_DIR}/session-${language}")
    set_tests_properties(ra-session-${language} PROPERTIES TIMEOUT 300
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy;LC_ALL=;LC_MESSAGES=;LANG=${language}.UTF-8")
endforeach()
