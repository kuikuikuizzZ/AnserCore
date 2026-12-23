#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0
set -euo pipefail

# Build the shared evaluator independently of Chisel, DPI and the simulator.
lib=$(cd "$(dirname "$0")" && pwd)
out=${1:?expected an output directory}
mode=${2:-build}
case "$mode" in
    build|--test) ;;
    *) echo "Expected build or --test" >&2; exit 2 ;;
esac
sf="$lib/../../ext/softfloat"
mkdir -p "$out"
out=$(cd "$out" && pwd)
cc=${CC:-cc}
cxx=${CXX:-c++}
ar=${AR:-ar}
flags=(-std=c++20 -O2 -Wall -Wextra -Werror -fPIC -DTHREAD_LOCAL=thread_local -I"$lib/include" -I"$sf")

# A fresh archive cannot retain objects from a renamed or removed source file.
work=$(mktemp -d "$out/.softfu.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
mkdir "$work"/{sf,fu}
# Match the thread-local declarations on both sides of the C/C++ boundary.
(
    cd "$work/sf"
    "$cc" -std=c11 -O2 -fPIC -DTHREAD_LOCAL=_Thread_local -I"$sf" -c "$sf"/*.c
    "$ar" rcs "$work/libsoftfloat.a" ./*.o
    cp "$sf/LICENSE" "$work/SoftFloat-LICENSE"
)
(
    cd "$work/fu"
    "$cxx" "${flags[@]}" -c "$lib"/src/*.cpp
    "$ar" rcs "$work/libsoftfu.a" ./*.o
)

if [[ "$mode" == --test ]]; then
    for test in integer floating; do
        "$cxx" "${flags[@]}" -pthread "$lib/../../tests/soft_fu/$test.cpp" "$work/libsoftfu.a" "$work/libsoftfloat.a" -o "$work/$test"
        "$work/$test"
    done
    mv "$work"/{integer,floating} "$out/"
fi
mv "$work"/{libsoftfu.a,libsoftfloat.a,SoftFloat-LICENSE} "$out/"
