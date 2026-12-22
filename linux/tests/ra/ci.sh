#!/bin/bash
# RetroAchievements in the installed program, with a server on this machine:
# ci.sh PROGRAM ROM BUILD OUTPUT
exec python3 -B "$(dirname "$0")/run_ra.py" "$1" "$2" "$3/tests/swap_block.so" "$4"
