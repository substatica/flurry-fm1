#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 substatica
# Flurry's PC tests: the engine and the sky (tests/engine_test.c) with the host C compiler, warnings as errors, then
# the app's host-simulator scenarios (app/tests/*.txt; fm1-base's host build).
#   tests/run_tests.sh            (CC overrides the compiler; --no-host skips the scenarios)
set -e
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
mkdir -p build/tests
FLAGS="-std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -Wdouble-promotion -Iapp -Iplatform/fm1-base/include"
SRC="tests/engine_test.c app/dsp/engine.c app/sky.c"
[ -f platform/fm1-base/.pinned ] || sh tools/fetch_platform.sh
# (fastmath.h shifts a negative exponent left: UB that every compiler here does as meant; fm1-base's, not ours)
$CC $FLAGS -Wno-double-promotion -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=undefined $SRC -lm \
    -o build/tests/engine_test 2>/dev/null ||
    $CC $FLAGS -Wno-double-promotion $SRC -lm -o build/tests/engine_test   # (no sanitizers on this compiler)
# the engine and the sky alone, as the firmware builds them: no double, no libm
$CC $FLAGS -c app/dsp/engine.c -o build/tests/engine.o
$CC $FLAGS -c app/sky.c -o build/tests/sky.o
build/tests/engine_test
[ "$1" = "--no-host" ] && exit 0
sh tools/build.sh --host > build/tests/host_build.log 2>&1 || { tail -30 build/tests/host_build.log; exit 1; }
for t in app/tests/*.txt; do
    out="build/tests/$(basename "$t" .txt)"
    mkdir -p "$out"
    echo "scenario: $t"
    app/build/host/flurry_host "$t" "$out" > "$out/log.txt" 2>&1 || { grep -v "^  ok" "$out/log.txt" | tail -30; exit 1; }
    tail -1 "$out/log.txt"
done
echo "all tests passed"
