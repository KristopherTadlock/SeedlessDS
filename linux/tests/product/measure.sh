#!/bin/bash
# Builds the program of the last commit without screens beside this one and
# compares what both need while a game runs:
#   measure.sh PROGRAM ROM BUILD OUTPUT ARCHIVES
set -e
BEFORE=00e46d75193279a89227f7e346e4e80653269a42 # linux/frontend
build=$(realpath "$3") output=$(realpath "$4") archives=$(realpath "$5")
value() { sed -n "s/^$1:[A-Z]*=//p" "$build/CMakeCache.txt"; }
git fetch --depth 1 origin "$BEFORE"
test "$(git rev-parse "$BEFORE:core")" = "$(git rev-parse HEAD:core)"
rm -rf before && mkdir before
git archive "$BEFORE" linux app/src/main/assets LICENSE | tar -x -C before
rmdir before/core 2> /dev/null || true
ln -s ../core before/core
{
  cmake -S before/linux -B build-before -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr \
    -DBUILD_TESTING=OFF -DBUILD_SHARED_LIBS=ON -DSEEDLESS_PLATFORM=linux -DSEEDLESS_PGO=OFF \
    -DCMAKE_C_COMPILER="$(value CMAKE_C_COMPILER)" -DCMAKE_CXX_COMPILER="$(value CMAKE_CXX_COMPILER)" \
    -DSEEDLESS_THIRD_PARTY_DIR="$archives"
  cmake --build build-before
} > "$output/before-build.log" 2>&1 || { tail -60 "$output/before-build.log"; exit 1; }
exec python3 -B "$(dirname "$0")/measure.py" build-before/seedlessds "$1" "$2" "$build/tests/product/devices.so" "$output"
