#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 ECOS Team <ecos-all@ict.ac.cn>
# SPDX-License-Identifier: MulanPSL-2.0
set -euo pipefail

# ExuDpiCatalog supplies exu_opcodes.hpp in the selected output directory.
src=$(cd "$(dirname "$0")" && pwd)
lib="$src/../../model/soft_fu"
out=${1:?expected a directory containing exu_opcodes.hpp}
out=$(cd "$out" && pwd)
mode=${2:-build}
if [[ ! -f "$out/exu_opcodes.hpp" ]]; then
    echo "Missing $out/exu_opcodes.hpp. Run ExuDpiCatalog first." >&2
    exit 1
fi

# Build against this invocation's libraries only. Publish after all checks pass.
work=$(mktemp -d "$out/.exu-dpi.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
bash "$lib/build.sh" "$work" "$mode"

cxx=${CXX:-c++}
flags=(-std=c++20 -O2 -fPIC -Wall -Wextra -Werror -I"$lib/include" -I"$src" -I"$src/../../ext/softfloat" -DTHREAD_LOCAL=thread_local -I"$out")
cd "$work"
"$cxx" "${flags[@]}" -c "$src"/{exu_dpi,exu_dispatch}.cpp
"${AR:-ar}" rcs libexu_dpi.a exu_dpi.o exu_dispatch.o
if [[ "$mode" == --test ]]; then
    "$cxx" "${flags[@]}" "$src"/../../tests/exu_dpi/abi_test.cpp libexu_dpi.a libsoftfu.a libsoftfloat.a -o abi_test
    ./abi_test
    "$cxx" -shared exu_dpi.o exu_dispatch.o libsoftfu.a libsoftfloat.a -o libexu_vectors.so
    python3 "$src/../../tests/exu_dpi/check_vectors.py" "$out/exu_opcodes.hpp" "$work/libexu_vectors.so"
    mv integer floating abi_test "$out/"
fi
mv libexu_dpi.a libsoftfu.a libsoftfloat.a SoftFloat-LICENSE "$out/"
