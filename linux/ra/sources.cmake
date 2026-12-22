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
    account.cpp
    draw.cpp
    http_curl.cpp
    layer.cpp
    pictures.cpp
    png.cpp
    screens.cpp
    session.cpp
    settings_rows.cpp
    sound.cpp
    worker.cpp)

pkg_check_modules(CURL REQUIRED IMPORTED_TARGET libcurl>=7.85)
find_package(ZLIB REQUIRED)

# rcheevos and ra_core.c are the app's: the same files, built for Linux.
set(RCHEEVOS "${APP}/cpp/rcheevos")
if(NOT EXISTS "${RCHEEVOS}/src/rc_client.c")
    message(FATAL_ERROR "app/src/main/cpp/rcheevos is empty: git submodule update --init app/src/main/cpp/rcheevos")
endif()
file(GLOB RCHEEVOS_SOURCES
    "${RCHEEVOS}/src/rcheevos/*.c" "${RCHEEVOS}/src/rapi/*.c" "${RCHEEVOS}/src/rhash/*.c"
    "${RCHEEVOS}/src/rc_client.c" "${RCHEEVOS}/src/rc_util.c" "${RCHEEVOS}/src/rc_compat.c"
    "${RCHEEVOS}/src/rc_version.c")
add_library(seedless_rcheevos STATIC ${RCHEEVOS_SOURCES})
target_include_directories(seedless_rcheevos SYSTEM PUBLIC "${RCHEEVOS}/include" PRIVATE "${RCHEEVOS}/src")
target_compile_definitions(seedless_rcheevos PRIVATE RC_DISABLE_LUA=1 _GNU_SOURCE PUBLIC RC_CLIENT_SUPPORTS_HASH=1)
target_compile_options(seedless_rcheevos PRIVATE -ffixed-x18 -fvisibility=hidden)
add_library(seedless_ra_core STATIC "${APP}/cpp/ra_core.c")
target_include_directories(seedless_ra_core PUBLIC "${APP}/cpp")
target_compile_definitions(seedless_ra_core PRIVATE _GNU_SOURCE)
target_compile_options(seedless_ra_core PRIVATE -Wall -Wextra -ffixed-x18)
target_link_libraries(seedless_ra_core PUBLIC seedless_rcheevos)
set_target_properties(seedless_rcheevos seedless_ra_core PROPERTIES C_STANDARD 17 C_EXTENSIONS ON)

set(SEEDLESS_RA_LIBRARIES seedless_ra_core PkgConfig::CURL ZLIB::ZLIB)

install(FILES "${RCHEEVOS}/LICENSE" DESTINATION "${DATA}/licenses" RENAME rcheevos-MIT.txt)
