# RetroAchievements. This part's own file: the main CMakeLists.txt only
# includes it.
#
#   SEEDLESS_RA_SOURCES     C and C++ files, from this folder on
#   SEEDLESS_RA_LIBRARIES   what they need besides SDL2 and Dear ImGui, such as
#                           libcurl and the rcheevos in app/src/main/cpp
# install() commands go here too; name each file in tests/installed.d/ra.txt.
# Every library that is built here needs -ffixed-x18 and has to be STATIC or
# OBJECT: see SEEDLESS_TARGETS in the main file.
set(SEEDLESS_RA_SOURCES
    screens_stub.cpp
    stubs.c)
set(SEEDLESS_RA_LIBRARIES)
