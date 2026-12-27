#!/bin/sh
# Host tests for the computer player of Connect 4.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
gcc -std=gnu11 -O2 -g -fsanitize=address,undefined -Wall -Wextra -Werror -Wno-unused-parameter \
    -fno-builtin -Iapi tests/connect4/test_connect4.c -o "$T/connect4"
"$T/connect4"
