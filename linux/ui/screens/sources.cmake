# The settings, states, cheats and help screens. This part's own file: the main
# CMakeLists.txt only includes it.
#
#   SEEDLESS_SCREENS_SOURCES    C and C++ files, from this folder on
#   SEEDLESS_SCREENS_LIBRARIES  what they need besides SDL2 and Dear ImGui
# install() commands go here too; name each file in
# tests/installed.d/screens.txt.
set(SEEDLESS_SCREENS_SOURCES
    cheat_list.cpp
    cheats_core.c
    cheats_screen.cpp
    info.cpp
    keymap_screen.cpp
    parts.cpp
    settings.cpp
    states.cpp)
set(SEEDLESS_SCREENS_LIBRARIES)

# The one file that looks into the core, so it is compiled as the core is.
set_source_files_properties(ui/screens/cheats_core.c PROPERTIES
    INCLUDE_DIRECTORIES "$<TARGET_PROPERTY:recon_fn,INCLUDE_DIRECTORIES>;${SEEDLESS_CORE_DIR}/src"
    COMPILE_DEFINITIONS "$<TARGET_PROPERTY:recon_fn,COMPILE_DEFINITIONS>"
    COMPILE_OPTIONS "-fno-strict-aliasing")

# The licences of what the program is made of. Those of the fonts and of Dear
# ImGui come with them, in the main file. The others of the app are for what is
# only on Android, or for files that are not installed here (box art, the
# database of cheats).
set(LICENSES
    00-SeedlessDS-notices
    Apache-2.0
    BIOS-BSD-2-Clause
    FXAA-BSD-3-Clause
    GPL-2.0
    GPL-3.0
    GPL-shader-notices
    HQ2X-GPL
    LGPL-3.0
    LZMA-public-domain
    Lua-MIT
    Quilez-public-domain
    SMAA
    Scale2X-GPL
    Scanline-public-domain
    libarchive-notices
    melonDS-game-database
    rcheevos-MIT
    rcheevos-extra-notices
    unarr-authors
    unarr-notices)
foreach(license ${LICENSES})
    install(FILES "${ASSETS}/licenses/${license}.txt" DESTINATION "${CMAKE_INSTALL_DATADIR}/seedlessds/licenses")
endforeach()
