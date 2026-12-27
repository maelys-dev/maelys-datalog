#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
# From the root, run "bash bench/xlarge/run.sh NEW_OUTPUT_DIRECTORY [release|guard|sanitize|wasm]".
set -euo pipefail
umask 077
out=${1:?pass a new output directory outside the checkout}
mode=${2:-release}
cc=${CC:-cc}
flags=()
extra=()
case "$mode" in
  wasm) ;;
  release) flags=(-fstack-usage) ;;
  guard) extra=(-DMEASURE_ALLOCATIONS bench/xlarge/allocations.c) ;;
  sanitize) flags=('-fsanitize=address,undefined' -fno-sanitize-recover=all -fno-omit-frame-pointer) ;;
  *) echo "unknown mode $mode" >&2; exit 2 ;;
esac
mkdir "$out"
out=$(cd "$out" && pwd)
git rev-parse HEAD
if [[ $mode == wasm ]]; then
  export EM_CACHE=${EM_CACHE:-"$out/cache"}
  emcc --version
  node --version
else
  "$cc" --version
fi
python3 -B bench/xlarge/test_study.py
for profile in SMALL LARGE; do
  large=OFF
  if [[ $profile == LARGE ]]; then large=ON; fi
  build="$out/$profile"
  sdk="$build/sdk"
  if [[ $mode == wasm ]]; then
    # Standalone wasm32 C experiment. No packaging or change to the JS binding.
    files=()
    inventory=(bench/session_storage_inventory_runtime.c bench/session_storage_inventory_solver.c)
    while IFS= read -r source; do
      case "$source" in
        ''|'#'*) continue ;;
        src/runtime/maelys_datalog_runtime.c|src/core/maelys_datalog_solver.c) ;;
        *) inventory+=("$source") ;;
      esac
      files+=("$source")
    done < <(cat build-support/{core,standard,native}-sources.txt)
    opts=(-O2 -sSTACK_SIZE=1048576 -sINITIAL_MEMORY=33554432 -sENVIRONMENT=node
          -sSTACK_OVERFLOW_CHECK=2 "-DMAELYS_DATALOG_PROFILE_$profile" -I. -Iinclude)
    emcc "${opts[@]}" "${files[@]}" bench/xlarge/probe.c -o "$build.js"
    node "$build.js" > "$out/$profile.csv"
    emcc "${opts[@]}" "${inventory[@]}" -o "$build-inventory.js"
    node "$build-inventory.js" > "$out/$profile-inventory.csv"
    continue
  fi
  bash tools/session_storage_inventory.sh "$profile" > "$out/$profile-inventory.csv"
  cflags="${flags[*]}"
  if [[ $mode == guard ]]; then cflags="-include \"$PWD/tests/fixtures/allocation_guard.h\""; fi
  cmake -S . -B "$build" -DCMAKE_C_COMPILER="$cc" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_FLAGS="$cflags" -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_TESTING=OFF \
    -DMAELYS_DATALOG_PROFILE_LARGE="$large"
  cmake --build "$build" --target maelys_datalog --parallel 4
  for part in sdk-static sdk; do
    cmake --install "$build" --prefix "$sdk" --component "$part"
  done
  "$cc" -std=c11 -Wall -Wextra -Werror -O2 ${flags[@]+"${flags[@]}"} -I"$sdk/include" \
    bench/xlarge/probe.c ${extra[@]+"${extra[@]}"} "$sdk/lib/libmaelys_datalog.a" -o "$build/probe"
  "$build/probe" > "$out/$profile.csv"
done
python3 -B bench/xlarge/study.py "$out"
