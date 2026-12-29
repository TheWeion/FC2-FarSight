#!/bin/sh
# Runs the tests that need no game. Run from anywhere.
set -e
cd "$(dirname "$0")/.."
mkdir -p build-tests
g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined -Isrc tests/logic.cpp src/controls.cpp -o build-tests/logic
build-tests/logic
