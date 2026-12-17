#!/bin/sh
# Use the x64 MinGW-w64 cross compiler, or CC=gcc in MSYS2 UCRT64.
set -eu
cd "$(dirname "$0")"
: "${CC:=x86_64-w64-mingw32-gcc}"
mkdir -p build
"$CC" -std=c11 -Os -Wall -Wextra -Werror -s -municode -mwindows \
  -Wl,--dynamicbase,--nxcompat,--high-entropy-va,--no-insert-timestamp \
  src/PwaIcons.c -o build/PwaIcons.exe -lshell32 -lole32 -lshlwapi -luuid -luser32
