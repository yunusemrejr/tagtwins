#!/usr/bin/env bash
# Compile and run the kernels with ASan and UBSan.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
inc="${PLANTBENCH_INCLUDE:-$here/../plantbench/include}"
out="$(mktemp -d)"
trap 'rm -rf "$out"' EXIT
cc="${CLANG:-clang}"
cxx="${CLANGXX:-clang++}"
san=(-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
"$cc" -std=c99 -Wall -Wextra -pedantic -Werror -O1 -g "${san[@]}" -c "$here/core/tagtwins_core.c" -o "$out/core.o"
"$cc" -std=c99 -Wall -Wextra -pedantic -Werror -O1 -g "${san[@]}" -I"$inc" -c "$here/../plantbench/csrc/plb_stats.c" -o "$out/stats.o"
"$cxx" -std=c++17 -Wall -Wextra -pedantic -Werror -O1 -g "${san[@]}" -I"$inc" -c "$here/ml/tagtwins_ml.cpp" -o "$out/ml.o"
"$cxx" -std=c++17 -Wall -Wextra -pedantic -Werror -O1 -g "${san[@]}" -c "$here/tests/kernel_test.cpp" -o "$out/test.o"
"$cxx" "${san[@]}" "$out/core.o" "$out/stats.o" "$out/ml.o" "$out/test.o" -o "$out/kernel_test"
ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 UBSAN_OPTIONS=print_stacktrace=1 "$out/kernel_test"
"$cxx" -std=c++17 -Wall -Wextra -pedantic -Werror -O1 -g "${san[@]}" -c "$here/tests/coarse_copy_test.cpp" -o "$out/coarse_test.o"
"$cxx" "${san[@]}" "$out/core.o" "$out/stats.o" "$out/ml.o" "$out/coarse_test.o" -o "$out/coarse_test"
ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 UBSAN_OPTIONS=print_stacktrace=1 "$out/coarse_test"
