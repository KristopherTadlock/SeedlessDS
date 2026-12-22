# The touch controls and how the picture is turned. This part's own file: the
# main CMakeLists.txt only includes it.
#
#   SEEDLESS_PLAY_SOURCES   C and C++ files, from this folder on
#   SEEDLESS_PLAY_LIBRARIES what they need besides SDL2 and Dear ImGui
# install() commands go here too; name each file in tests/installed.d/play.txt.
set(SEEDLESS_PLAY_SOURCES
    controls.cpp
    edit_controls.cpp
    play.cpp
    presets.cpp)
set(SEEDLESS_PLAY_LIBRARIES)
