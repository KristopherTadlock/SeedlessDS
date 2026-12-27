# SeedlessDS for Linux: an SDL2 program around the core in ../core.
#
#   cmake -S linux -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
#
#   SEEDLESS_THIRD_PARTY_DIR  a writable folder with the core's three source
#                             archives, for a build without network
#   SEEDLESS_CJK_FONT         the font for Chinese and Japanese texts on the
#                             device; it may be missing there
#   SEEDLESS_TESTS            builds the tests too, for ctest
#
# It needs SDL2, OpenGL ES 2, zlib, libcurl and Python 3, and an AArch64
# compiler: GCC or Clang. The submodules core (with its own),
# linux/third_party/imgui and app/src/main/cpp/rcheevos have to be there.
cmake_minimum_required(VERSION 3.18)
project(seedlessds C CXX ASM)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
option(SEEDLESS_TESTS "Build the tests" OFF)
set(SEEDLESS_CJK_FONT "/usr/share/fonts/thimsy/NotoSansCJK-Regular.ttc" CACHE STRING "The font for Chinese and Japanese")

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../core/cmake/seedlessds-core.cmake")
    message(FATAL_ERROR "core is empty: git submodule update --init --recursive core")
endif()
set(IMGUI "${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui")
if(NOT EXISTS "${IMGUI}/imgui.cpp")
    message(FATAL_ERROR "linux/third_party/imgui is empty: git submodule update --init linux/third_party/imgui")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../core/cmake/seedlessds-core.cmake")

set(APP "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main")
set(ASSETS "${APP}/assets")
set(DATA "${CMAKE_INSTALL_DATADIR}/seedlessds")

# --- made from the app's files ---

set(GENERATED "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/res/v101")
set(LINUX_STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/res/linux")
add_custom_command(
    OUTPUT "${GENERATED}/strings_table.c" "${GENERATED}/strings_table.h"
    COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/strings_gen.py"
        "${STRINGS}" "${LINUX_STRINGS}" "${GENERATED}"
    DEPENDS tools/strings_gen.py "${STRINGS}/values/strings.xml" "${STRINGS}/values-zh/strings.xml"
        "${LINUX_STRINGS}/values/strings.xml" "${LINUX_STRINGS}/values-zh/strings.xml"
    COMMENT "Making the string table" VERBATIM)
set(FONTS)
foreach(font manrope-500 manrope-700 space_grotesk-600)
    string(REGEX MATCH "^(.*)-(.*)$" _ "${font}")
    set(from "${APP}/res/font/${CMAKE_MATCH_1}.ttf")
    set(weight "${CMAKE_MATCH_2}")
    add_custom_command(
        OUTPUT "${GENERATED}/fonts/${font}.ttf"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED}/fonts"
        COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/tools/font_instance.py"
            "${from}" "${weight}" "${GENERATED}/fonts/${font}.ttf"
        DEPENDS tools/font_instance.py "${from}"
        COMMENT "Making the font ${font}" VERBATIM)
    list(APPEND FONTS "${GENERATED}/fonts/${font}.ttf")
endforeach()
add_custom_target(seedless_generated ALL
    DEPENDS "${GENERATED}/strings_table.c" "${GENERATED}/strings_table.h" ${FONTS})

# --- Dear ImGui: its drawing, not its windows ---

add_library(imgui STATIC
    "${IMGUI}/imgui.cpp"
    "${IMGUI}/imgui_draw.cpp"
    "${IMGUI}/imgui_tables.cpp"
    "${IMGUI}/imgui_widgets.cpp"
    "${IMGUI}/backends/imgui_impl_opengl3.cpp")
target_include_directories(imgui SYSTEM PUBLIC "${IMGUI}")
target_compile_definitions(imgui PUBLIC
    IMGUI_IMPL_OPENGL_ES2 IMGUI_USE_WCHAR32 IMGUI_DISABLE_OBSOLETE_FUNCTIONS
    IMGUI_DISABLE_DEMO_WINDOWS IMGUI_DISABLE_DEBUG_TOOLS)
# The core's recompiled code uses x18 and calls into the program.
target_compile_options(imgui PRIVATE -ffixed-x18)
target_link_libraries(imgui PUBLIC GLESv2)
set_target_properties(imgui PROPERTIES CXX_STANDARD 20)

# --- the program ---

# Each folder has a file with its sources: see ui/README.md.
include(ui/screens/sources.cmake)
include(play/sources.cmake)
include(ra/sources.cmake)
list(TRANSFORM SEEDLESS_SCREENS_SOURCES PREPEND ui/screens/)
list(TRANSFORM SEEDLESS_PLAY_SOURCES PREPEND play/)
list(TRANSFORM SEEDLESS_RA_SOURCES PREPEND ra/)

# What needs neither OpenGL nor the core.
add_library(seedless_parts OBJECT
    src/assets.c
    src/input.c
    src/layout.c
    src/prefs.c
    src/saves.c
    ui/model/control_layout.cpp
    ui/model/keymap.cpp
    ui/model/menu_cursor.cpp
    ui/model/prefs_file.cpp
    ui/model/profiles.cpp
    ui/model/settings.cpp)
# The screens' own library. The tests give it an app of their own.
add_library(seedless_ui OBJECT
    ui/dialogs.cpp
    ui/font.cpp
    ui/game_menu.cpp
    ui/strings.cpp
    ui/text_entry.cpp
    ui/ui.cpp
    ui/widgets.cpp
    "${GENERATED}/strings_table.c")
add_library(seedless_screens OBJECT ${SEEDLESS_SCREENS_SOURCES})
add_library(seedless_play OBJECT ${SEEDLESS_PLAY_SOURCES})
add_library(seedless_ra OBJECT ${SEEDLESS_RA_SOURCES})
target_link_libraries(seedless_ui PUBLIC ${CMAKE_DL_LIBS})
target_link_libraries(seedless_screens PUBLIC ${SEEDLESS_SCREENS_LIBRARIES})
target_link_libraries(seedless_play PUBLIC ${SEEDLESS_PLAY_LIBRARIES})
target_link_libraries(seedless_ra PUBLIC ${SEEDLESS_RA_LIBRARIES})
add_executable(seedlessds
    src/audio.c
    src/main.c
    src/video.c)
target_link_libraries(seedlessds PRIVATE
    seedless_parts seedless_ui seedless_screens seedless_play seedless_ra recon_fn)

# For the program's own targets, also those of the tests.
function(seedless_target target)
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ui"
        "${GENERATED}" "${SEEDLESS_CORE_DIR}/include")
    target_compile_definitions(${target} PRIVATE _GNU_SOURCE
        SEEDLESS_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/seedlessds" SEEDLESS_CJK_FONT="${SEEDLESS_CJK_FONT}")
    target_compile_options(${target} PRIVATE -Wall -Wextra -ffixed-x18)
    target_link_libraries(${target} PRIVATE imgui PkgConfig::SDL2 m Threads::Threads)
    set_target_properties(${target} PROPERTIES
        C_STANDARD 17 C_EXTENSIONS ON CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON LINKER_LANGUAGE CXX)
    add_dependencies(${target} seedless_generated)
endfunction()
foreach(target seedless_parts seedless_ui seedless_screens seedless_play seedless_ra seedlessds)
    seedless_target(${target})
endforeach()
if(SEEDLESS_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# --- the package ---

# The version of the app whose settings files the program follows, by its
# versionCode (1.0.1). Thimsy reads it before it writes them.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/prefs-version" "111\n")

install(TARGETS seedlessds RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES "${ASSETS}/game_database.xml" "${CMAKE_CURRENT_BINARY_DIR}/prefs-version" DESTINATION "${DATA}")
install(FILES "${ASSETS}/LC_default.dat" DESTINATION "${DATA}/config")
install(FILES
    "${ASSETS}/nds_bios_arm7_replacement.bin"
    "${ASSETS}/nds_bios_arm9_replacement.bin"
    DESTINATION "${DATA}/system")
install(DIRECTORY "${ASSETS}/shaders" DESTINATION "${DATA}")
install(FILES ${FONTS} DESTINATION "${DATA}/fonts")
install(FILES "${ASSETS}/licenses/Manrope-OFL.txt" "${ASSETS}/licenses/SpaceGrotesk-OFL.txt" DESTINATION "${DATA}/licenses")
install(FILES "${IMGUI}/LICENSE.txt" DESTINATION "${DATA}/licenses" RENAME DearImGui-MIT.txt)
