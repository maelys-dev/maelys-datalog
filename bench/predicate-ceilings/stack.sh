#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Run from the candidate tree, with a clean baseline and a disposable output dir.
set -eu
driver=$PWD/bench/predicate-ceilings/stack.c
candidate=$PWD
base=$1
out=$2
mkdir -p "$out"
for v in base new; do
    tree=$base
    opts=
    if test "$v" = new; then tree=$candidate; opts=-DCONFIGURE_SMALL; fi
    (
        cd "$tree"
        # Sample at the common source lookup inside count/min/max/sum.
        # Use a copy so neither tree nor the production runtime is instrumented.
        sed '/^static maelys_result_t aggregate_source(/,/^}/ {
          /) {/a\
    extern void quota_sample(void); quota_sample();
        }' src/core/maelys_datalog_solver.c > "$out/$v.c"
        sources=$(sed -n '/^[^#]/p' build-support/core-sources.txt build-support/standard-sources.txt \
            build-support/native-sources.txt | grep -v 'maelys_datalog_solver.c')
        for target in native wasm; do
            bin=$out/$target-$v
            if test "$target" = native; then
                clang -O2 -std=gnu11 -I. -Iinclude $opts "$driver" "$out/$v.c" $sources -o "$bin"
                "$bin" 64
                if test "$v" = new; then "$bin" 128; fi
            else
                emcc -O2 -std=gnu11 -I. -Iinclude $opts "$driver" "$out/$v.c" $sources \
                    -sSTACK_SIZE=1048576 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=node -o "$bin.js"
                node "$bin.js" 64
                if test "$v" = new; then node "$bin.js" 128; fi
            fi
        done
    )
done
