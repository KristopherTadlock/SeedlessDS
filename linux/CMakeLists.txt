# SeedlessDS for Linux: an SDL2 program around the core in ../core.
#
#   cmake -S linux -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
#
#   SEEDLESS_THIRD_PARTY_DIR  a writable folder with the core's three source
#                             archives, for a build without network
#   SEEDLESS_TESTS            builds the tests too, for ctest
#
# It needs SDL2, OpenGL ES 2 and zlib, and an AArch64 compiler: GCC or Clang.
cmake_minimum_required(VERSION 3.18)
project(seedlessds C CXX ASM)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
option(SEEDLESS_TESTS "Build the tests" OFF)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../core/cmake/seedlessds-core.cmake")
    message(FATAL_ERROR "core is empty: git submodule update --init --recursive core")
endif()
include("${CMAKE_CURRENT_SOURCE_DIR}/../core/cmake/seedlessds-core.cmake")

# What the tests use too; the program adds the core.
add_library(seedless_parts OBJECT
    src/assets.c
    src/input.c
    src/layout.c
    src/prefs.c
    src/saves.c)
add_executable(seedlessds
    src/audio.c
    src/main.c
    src/video.c)
target_link_libraries(seedlessds PRIVATE seedless_parts recon_fn)
target_compile_definitions(seedlessds PRIVATE
    SEEDLESS_DATA_DIR="${CMAKE_INSTALL_FULL_DATADIR}/seedlessds")

set(SEEDLESS_TARGETS seedless_parts seedlessds)
if(SEEDLESS_TESTS)
    enable_testing()
    add_subdirectory(tests)
    list(APPEND SEEDLESS_TARGETS seedless_units seedless_layout)
endif()
foreach(target ${SEEDLESS_TARGETS})
    target_include_directories(${target} PRIVATE src "${SEEDLESS_CORE_DIR}/include")
    target_compile_definitions(${target} PRIVATE _GNU_SOURCE)
    # The core's recompiled code uses x18 and calls into the program.
    target_compile_options(${target} PRIVATE -Wall -Wextra -ffixed-x18)
    target_link_libraries(${target} PRIVATE PkgConfig::SDL2 m Threads::Threads)
    set_target_properties(${target} PROPERTIES C_STANDARD 17 C_EXTENSIONS ON LINKER_LANGUAGE CXX)
endforeach()

# The version of the app whose settings files the program follows, by its
# versionCode (1.0.1). Thimsy reads it before it writes them.
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/prefs-version" "111\n")

set(ASSETS "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/main/assets")
set(DATA "${CMAKE_INSTALL_DATADIR}/seedlessds")
install(TARGETS seedlessds RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES "${ASSETS}/game_database.xml" "${CMAKE_CURRENT_BINARY_DIR}/prefs-version" DESTINATION "${DATA}")
install(FILES "${ASSETS}/LC_default.dat" DESTINATION "${DATA}/config")
install(FILES
    "${ASSETS}/nds_bios_arm7_replacement.bin"
    "${ASSETS}/nds_bios_arm9_replacement.bin"
    DESTINATION "${DATA}/system")
install(DIRECTORY "${ASSETS}/shaders" DESTINATION "${DATA}")
