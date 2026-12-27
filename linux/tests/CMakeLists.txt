# The program's parts on their own. run_game.py, which needs a display, tests
# the whole program and is not part of ctest.
#
# The parts of ui/README.md have their own files in screens/, play/ and ra/.
# Each executable needs seedless_target() of the main file.
foreach(name units layout)
    add_executable(seedless_${name} ${name}.c)
    target_link_libraries(seedless_${name} PRIVATE seedless_parts)
    seedless_target(seedless_${name})
endforeach()
add_test(NAME units COMMAND seedless_units "${CMAKE_CURRENT_BINARY_DIR}/units")
set_tests_properties(units PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
add_test(NAME layout COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/layout_test.py"
    $<TARGET_FILE:seedless_layout> "${CMAKE_CURRENT_SOURCE_DIR}/seedless_layout_golden.json")

add_test(NAME tools COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/tools_test.py" "${APP}/res/font"
    "${STRINGS}" "${LINUX_STRINGS}")

add_executable(seedless_models ui/models.cpp ui/no_ui.c)
target_link_libraries(seedless_models PRIVATE seedless_parts)
seedless_target(seedless_models)
add_test(NAME models COMMAND seedless_models "${CMAKE_CURRENT_SOURCE_DIR}/ui/fixtures" "${CMAKE_CURRENT_BINARY_DIR}/models")

# The menu with an app that only notes what it is asked for.
# seedless_fake_app and ui/harness.h are for the tests of the other parts too.
add_library(seedless_fake_app OBJECT ui/fake_app.cpp)
target_compile_definitions(seedless_fake_app PRIVATE TEST_FONTS="${GENERATED}/fonts")
seedless_target(seedless_fake_app)
add_executable(seedless_menu ui/menu.cpp ui/fake_plane.cpp)
target_link_libraries(seedless_menu PRIVATE seedless_parts seedless_ui seedless_fake_app)
seedless_target(seedless_menu)
set_target_properties(seedless_menu PROPERTIES ENABLE_EXPORTS ON)
foreach(language en zh)
    add_test(NAME menu-${language} COMMAND seedless_menu)
    set_tests_properties(menu-${language} PROPERTIES
        ENVIRONMENT "SDL_VIDEODRIVER=dummy;LC_ALL=;LC_MESSAGES=;LANG=${language}.UTF-8")
endforeach()

foreach(part screens play ra product)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${part}/CMakeLists.txt")
        add_subdirectory(${part})
    endif()
endforeach()

# for run_game.py
add_library(seedless_swap_block MODULE swap_block.c)
target_compile_definitions(seedless_swap_block PRIVATE _GNU_SOURCE)
set_target_properties(seedless_swap_block PROPERTIES PREFIX "" OUTPUT_NAME swap_block)
