#!/bin/bash
# RetroAchievements in the installed program, with a server on this machine,
# and its tests again with the compiler's checks for memory and threads:
# ci.sh PROGRAM ROM BUILD OUTPUT
here=$(cd "$(dirname "$0")" && pwd)
build=$(realpath "$3") output=$(realpath "$4")
failed=
python3 -B "$here/run_ra.py" "$1" "$2" "$build/tests/swap_block.so" "$4" || failed=1

value() { sed -n "s/^$1:[A-Z]*=//p" "$build/CMakeCache.txt"; }
for check in thread address,undefined; do
  name=ra-${check%,*}
  echo "== -fsanitize=$check"
  flags="-g -O1 -fno-omit-frame-pointer -fsanitize=$check"
  if ! { cmake -S "$here/../.." -B "$build-$name" -G Ninja -DCMAKE_BUILD_TYPE=None \
           -DCMAKE_C_COMPILER="$(value CMAKE_C_COMPILER)" -DCMAKE_CXX_COMPILER="$(value CMAKE_CXX_COMPILER)" \
           -DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags" -DSEEDLESS_PLATFORM=linux -DSEEDLESS_PGO=OFF \
           -DSEEDLESS_TESTS=ON -DSEEDLESS_THIRD_PARTY_DIR="$(value SEEDLESS_THIRD_PARTY_DIR)" &&
         cmake --build "$build-$name" --target seedless_ra_units seedless_ra_http seedless_ra_session; } \
       > "$output/$name-build.log" 2>&1; then
    tail -60 "$output/$name-build.log"
    failed=1
    continue
  fi
  # The same places in memory each time: the check for threads needs them.
  TSAN_OPTIONS="halt_on_error=0:exitcode=66:suppressions=$here/tsan.txt" UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
    setarch -R ctest --test-dir "$build-$name" -R '^ra-' --output-on-failure || failed=1
done
[ -z "$failed" ]
