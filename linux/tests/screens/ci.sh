#!/bin/sh
# ci.sh PROGRAM ROM BUILD OUTPUT: the installed program with its screens open.
set -e
exec python3 -B "$(dirname "$0")/run_screens.py" "$1" "$2" "$3/tests/swap_block.so" "$4"
