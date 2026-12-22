#!/bin/bash
# The installed program with a touch screen that a preloaded library makes up:
# ci.sh PROGRAM ROM BUILD OUTPUT
set -e
exec python3 -B "$(dirname "$0")/run_play.py" "$1" "$2" "$3/tests/swap_block.so" "$4" "$3/tests/play/fake_touch.so"
