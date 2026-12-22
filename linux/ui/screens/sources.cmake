# The settings, states, cheats and help screens. This part's own file: the main
# CMakeLists.txt only includes it.
#
#   SEEDLESS_SCREENS_SOURCES    C and C++ files, from this folder on
#   SEEDLESS_SCREENS_LIBRARIES  what they need besides SDL2 and Dear ImGui
# install() commands go here too; name each file in
# tests/installed.d/screens.txt.
set(SEEDLESS_SCREENS_SOURCES
    stubs.cpp)
set(SEEDLESS_SCREENS_LIBRARIES)
