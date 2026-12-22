#!/bin/bash
# The whole installed program with a pad, a touch screen and a keyboard that
# preloaded libraries make up: ci.sh PROGRAM ROM BUILD OUTPUT
set -e
exec python3 -B "$(dirname "$0")/run_product.py" "$1" "$2" "$3/tests/swap_block.so" "$4" \
  "$3/tests/play/fake_touch.so" "$3/tests/product/devices.so"
