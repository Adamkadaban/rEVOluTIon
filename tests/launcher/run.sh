#!/bin/sh
# Host tests for the launcher. With SHOTS=directory, also save screenshots of it
# with the apps in jailbreak/.
set -e
cd "$(dirname "$0")/../.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export ASAN_OPTIONS=detect_leaks=0
version=${EVOKER_VERSION:-$(python3 -c 'import json; print(json.load(open("jailbreak/package.json"))["version"])')}
gcc -std=gnu11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Werror -fno-builtin \
    "-DEVOKER_VERSION=\"$version\"" -Iapi tests/launcher/test_launcher.c -o "$T/launcher"
"$T/launcher"
if [ -n "$SHOTS" ]; then
    "$T/launcher" jailbreak/apps/*.evapp DOOMA=640000 DOOMB=640000 DOOMC=640000 \
        DOOMD=560000 DOOMS0=9800 HELLO=290 GRAPH=1007 LINREGR=674 LEVELS=5200
fi
