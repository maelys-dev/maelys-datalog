# SMALL reference session experiment

The internal setter in [the private header](../../src/runtime/maelys_datalog_predicate_quotas_internal.h)
copies one bounded request at setup. It validates every entry before replacing
the old table. One allocation holds a size and at most 128 records of 66 bytes
each, plus alignment. The old table stays live until replacement succeeds.
Passing zero entries clears the request. Session construction resolves each
(name, arity) against the selected immutable program. The session borrows
neither the request nor its names. Zero blocks a relation. Omission means 64.
The getter reports the resolved ceiling even if global headroom is smaller.

Only the canonical fixed reference path admits nonempty requests, including
reductions and explicit defaults. A matching solve pointer or name does not
establish provider storage or intermediate-result semantics. The host cannot
enforce a smaller limit on a provider's intermediate facts by checking emitted
facts alone. Admission precedes requirements and prepare. An explicitly
selected legacy descriptor stays legacy. No installed header, binding,
program layout, profile or backend contract changes.

## Capacity audit

- SMALL stores its dense table in the old counter reservation. Each pool of
  1,024 facts fits 16-bit counters. The EDB and result each retain the original
  alignment and space for 128 size_t counters. Unused bytes remain reserved.
  Transaction resets clear counts. Acquiring a result copies the resolved
  ceiling bytes on both solve paths. LARGE keeps size_t counters and 256.
- The EDB checks individual and batch insertion, indexed insertion and the
  final recount. Ordinary input checks before deduplication. Retained snapshots
  and windows still canonicalize separately and keep their raw input bounds.
  Configured overflow reports the effective bound. Global admission still wins.
- The IDB merge charges only distinct tuples across rules and recursive
  rounds. Eight relations can fill either shared pool. There is no sum check
  and no reservation or borrowing between input and derived pools.
- Count and numeric aggregates, including Why-false, already have scratch for
  128 rule facts. The compile-time assertion ties the experiment to that
  bound. The standalone fact-set delta helper takes no session and has no
  runtime caller. It and the external emission guard retain the profile value.
- Program info and limit_get report the default. A session-aware estimator
  must obtain effective ceilings separately. Two raised relations can have
  16,384 candidate pairs instead of 4,096.
- Policy identity is independent of capacity. Execution identity extends the
  ordinary fixed-session hash only for changed bounds, using a versioned
  domain and ordered (one-byte program index, one-byte ceiling) pairs.
  The existing window check compares execution identities before attachment.

## Reproduction

Run the SMALL CTest target predicate_ceilings. Its fixture uses the guarded
library. Configure CMake with C flags
`-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`
and run the following commands from the source root. Use a fresh directory
outside the tree for each output. BASE is a clean 0.28.1 checkout.

```sh
cmake --build "$ASAN_BUILD" --target test_predicate_ceilings
ctest --test-dir "$ASAN_BUILD" -R '^predicate_ceilings$' --output-on-failure
python3 bench/predicate-ceilings/mutate.py "$ASAN_BUILD"
sh bench/predicate-ceilings/stack.sh "$BASE" "$STACK_OUTPUT"
```

The diagnostic stack build samples stack-pointer displacement from the
driver at aggregate source lookup, including the sampling call. Wasm measures
linear-memory stack only. Neither probe establishes a general maximum.

Compile replay.c against the historical SMALL and LARGE static SDKs. For the
candidate use the SMALL static archive, the source root on the include path
and -DCONFIGURE_SMALL. The driver checks entire enumerations for an allowed
request and its denied reverse. Compare all successful lines with LARGE in
the same order. FULL is a capacity error. Inputs, ranks and rules are invented
integer fixtures, including a requester-bound comparison. No application
policy or data is used.

Compile hot.c with the same options for the baseline and candidate SMALL
Release archives. Run measure.py with the two absolute executable paths and
a fresh output directory. Finish all builds before measuring. The orders
are ascending, descending, adjacent duplicates and alternating extremes.
Keep the minima, median and p95, including both pairs of identical-binary
controls and the reversed comparison. The 128-row case has no baseline.
For instruction evidence compile both consumers again with -DMEASURE_IR.
Run Callgrind with --instr-atstart=no. Arguments are configured (0 or 1),
order (0 to 3) and input size (64 or 128). Read the first client-request dump.
The measured region covers one warm native solve, query and release. No
Python, binding or application throughput conclusion follows.
