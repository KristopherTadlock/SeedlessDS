# The program's parts on their own. run_game.py, which needs a display, tests
# the whole program and is not part of ctest.
add_executable(seedless_units units.c)
target_link_libraries(seedless_units PRIVATE seedless_parts)
add_executable(seedless_layout layout.c)
target_link_libraries(seedless_layout PRIVATE seedless_parts)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME units COMMAND seedless_units "${CMAKE_CURRENT_BINARY_DIR}/units")
set_tests_properties(units PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy;SDL_AUDIODRIVER=dummy")
add_test(NAME layout COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/layout_test.py"
    $<TARGET_FILE:seedless_layout> "${CMAKE_CURRENT_SOURCE_DIR}/seedless_layout_golden.json")

# for run_game.py
add_library(seedless_swap_block MODULE swap_block.c)
target_compile_definitions(seedless_swap_block PRIVATE _GNU_SOURCE)
set_target_properties(seedless_swap_block PROPERTIES PREFIX "" OUTPUT_NAME swap_block)
