# Changelog

All notable changes to Maelys Datalog are documented in this file.

The project follows [Semantic Versioning](https://semver.org/) and uses the
format described by [Keep a Changelog](https://keepachangelog.com/).

## Unreleased

## 0.29.0 — 2026-12-26

### Added

- JavaScript `SolveResult.explainTrueStructured` and `explainFalseStructured`
  and Python `explain_true_structured` and `explain_false_structured` copy
  versioned proof or obstacle records from a live result. Both expose search
  truncation and preserve typed terms. Existing text methods are unchanged.
- `maelys/datalog_explanations.h` adds JSON v1 writers for prepared explanations
  and the optional reference session cache. The binding builds require this
  matching SDK. Rebuild private JS transports for protocol 3.

### Fixed

- Include the predicate name and arity in structured diagnostics for
  per-relation input overflows, including retained transactions and window
  updates. Host-detected per-relation overflows during external backend
  emission also report the name, arity, attempted count and effective limit.
  Existing messages, status codes and capacity limits are unchanged.

### Documentation

- Explain how to lower a session's total input and derived fact reserves while
  keeping the profile's per-relation ceiling. Add runnable examples for C,
  JavaScript and Python.

### Python performance review

David Bromberg confirmed runs 51966439269 and 51982865962 as the Python
performance basis for this release. Their original decisions and
`review_required` classifications are recorded below. Run 52008213076
and the targeted EPYC 7763 replay provide complementary observations.

#### Accepted hosted report

[Run 51966439269, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/51966439269/attempts/1)
measures `main` at `a492b718c765fba5819b6275658b972795a3d834` after #242
on Linux x86-64 with an AMD EPYC 7763. It compares v0.28.1
(`d4b4b7a9ad8935e91b04a5f991e317374fd6e323`) and the v0.11.1 anchor
(`0f247a7c81ec4a297f35ccee2bf007344f72ac7e`).

- Artifact: `python-performance-a492b718c765fba5819b6275658b972795a3d834`.
- `report.json` SHA-256:
  `30660549cf2bd92447ae8c65f65a2377998528ec925907eb9b3482bcdb22434a`.

The schema-4 report is release-eligible and retains `review_required`. The
three-request positive control was detected in both rounds for all 32 warm
case and build combinations. After screening against identical-binary
controls, 59 rows require review (28 against v0.28.1, 31 against v0.11.1).
For complete requests, 5 of 64 rows against v0.28.1 and 4 of 64 against
v0.11.1 exceed both the A/A floor and the matched null envelope in at
least one round. The only complete-request statistic that exceeds both
in both rounds is the SMALL-default p95 for seven symbolic facts with a
prepared session, against each reference.

| Reference | Round 1 | Round 2 | A/A floor | Null envelope |
| --- | --- | --- | --- | --- |
| v0.28.1 | +2.70% (+2.91 µs) | +2.57% (+2.80 µs) | 1.87% | 1.57% |
| v0.11.1 | +3.49% (+3.74 µs) | +5.33% (+5.65 µs) | 1.95% | 3.20% |

Several Release `solve` phase timings exceed both thresholds in both
rounds. No Release complete-request timing does so in both rounds.
The workload measures input, solve, query and close. It does not request
structured explanations.

On 2026-12-26, David Bromberg accepted the observed differences in this
named report, including the repeated p95 slowdowns against both
references. The decision preserves the report's original classification.

#### Complementary EPYC 7763 replay

[Run 51978859035, attempt 3](https://github.com/maelys-dev/maelys-datalog/actions/runs/51978859035/attempts/3)
compares v0.28.1, the parent of the #242 squash
(`f737a01544e48ac143dd602a731d677ad9dd61e6`), and the #242 squash
(`a492b718c765fba5819b6275658b972795a3d834`) on one Linux x86-64
AMD EPYC 7763 runner. It uses the same SMALL-default prepared case with
seven symbolic facts, two A/A pairs per binary in each block, independent
identical-binary samples, opposite orders for the two rounds, and 501
timed requests per round.

- Artifact: `python-242-p95-51978859035-3`.
- `replay.json` SHA-256:
  `587f9622e4bb39211840cf122bd3d480361a36546287003d74c9588d5c4acf55`.

Across the four rounds, the #242 squash's complete-request p95 changes
range from −1.97% to +0.62% against v0.28.1 and −2.24% to +0.77%
against its parent. No p95 slowdown crosses the A/A floor and matched
null envelope. Some identical-binary controls vary substantially. The
targeted replay does not reproduce a stable p95 slowdown. It supplements
the accepted hosted report, whose observation and classification stand.

#### Accepted hosted report on Intel Xeon 6975P-C

[Run 51982865962, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/51982865962/attempts/1)
measures `main` at `e9d73766ea328bf971e02d49299da8a4c233c60a` on Linux
x86-64 with an Intel Xeon 6975P-C. It uses the same workload and references
as run 51966439269, v0.28.1 and the v0.11.1 anchor. Only `CHANGELOG.md`
changed between the measured commits, and the Release native libraries
have identical SHA-256 hashes across the two runs.

- Artifact `python-performance-e9d73766ea328bf971e02d49299da8a4c233c60a`.
- `report.json` SHA-256
  `13ab315e60e771adeb3ad5979978429721cc73f352d8a9eb6d2e6e0a169a84a8`.

The schema-4 report is release-eligible and retains `review_required`.
The positive control was detected in both rounds for all 32 warm case
and build combinations. There are 90 rows requiring review, 53 against
v0.28.1 and 37 against v0.11.1. Against v0.28.1, 13 of 64 complete-request
rows exceed both thresholds in at least one round. The four rows that
do so in both rounds all measure 93 symbolic facts in a prepared session.

| Profile | Statistic | Round 1 | Round 2 |
| --- | --- | --- | --- |
| SMALL-Release | median | +1.29% (+5.15 µs) | +4.50% (+17.95 µs) |
| SMALL-Release | p95 | +1.59% (+6.58 µs) | +4.24% (+17.56 µs) |
| LARGE-Release | median | +2.65% (+10.55 µs) | +1.72% (+6.84 µs) |
| LARGE-Release | p95 | +2.06% (+8.52 µs) | +1.86% (+7.66 µs) |

No complete-request row triggers review against v0.11.1. The SMALL-default
p95 at seven symbolic facts in a prepared session stays within the
controls, at −0.41% and −1.35% against v0.28.1. The two hosted runs used
different processors, so the new measurements leave the earlier
observation and the complementary EPYC 7763 replay in their original
contexts.

On 2026-12-26, David Bromberg accepted the observed differences in
run 51982865962, including the four repeated Release exceedances above.
The decision preserves the report's original classification.

#### Complementary hosted observation on AMD EPYC 9V74

[Run 52008213076, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/52008213076/attempts/1)
measures `main` at `37a3466fef1563fefa2260e931e6d64bbcb15c3b` on Linux
x86-64 with an AMD EPYC 9V74. Only `CHANGELOG.md` changed since the two
accepted runs. The workload, output hashes and reference commits match
those runs. The three runs used different processor models.

- Artifact `python-performance-37a3466fef1563fefa2260e931e6d64bbcb15c3b`.
- `report.json` SHA-256
  `7c23745455bc387278e57fc7c8a5e39516d358d66a64ac017c798e6939fd04e3`.

The schema-4 report is release-eligible and retains `review_required`.
The positive control was detected in both rounds for all 32 warm case
and build combinations. There are 88 rows requiring review, 47 against
v0.28.1 and 41 against v0.11.1. Against v0.28.1, 15 of 64 complete-request
rows exceed both the A/A floor and the matched null envelope in at
least one round. Two do so in both rounds, both at 93 integer facts in
SMALL-default. No complete-request row triggers review against v0.11.1.

| SMALL-default case | Complete-request statistic | Round 1 | Round 2 | A/A floor | Null envelope |
| --- | --- | --- | --- | --- | --- |
| 93 integers, prepared | median | +3.18% | +1.62% | 1.30% | 1.54% |
| 93 integers, solve | median | +2.68% | +2.12% | 1.65% | 1.24% |

The SMALL-default complete-request p95 for seven symbolic facts in a
prepared session was +1.10% and +2.69% against v0.28.1, within the 3.26%
null envelope. This agrees with the lack of a repeated exceedance in
the targeted EPYC 7763 replay. The four repeated Release exceedances at
93 symbolic facts in the accepted Intel report did not recur. These
observations preserve the findings and classifications of both accepted
reports.

## 0.28.1 — 2026-12-17

### Fixed

- Solver diagnostics use readable messages and actionable hints, identify the
  derivation-round capacity, and clarify arithmetic overflow without changing
  diagnostic codes or statuses. Unsafe-variable diagnostics identify the source
  name and position; stratification failures point to the responsible rule.
  Arithmetic comparisons are documented as checks that never bind variables.
- Populate structured capacity details for input EDB string/text and raw batch
  failures, including Python's bounded staging rejection. Clarify Python domain
  re-registration conflicts and document result leases and fingerprint coverage.

### Clarified

- Manifest `strict_loading` and `fail_closed` are required, reserved booleans
  without behavioral effect: every load is atomic and rejects invalid enabled
  policies. Disabled source files are not read or hash-checked; enabled test-only
  policies require explicit permission for the entire manifest to load.

### Python performance review for 0.28.1

#### Accepted hosted report on Intel x86-64

[Run 50022372833, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/50022372833/attempts/1)
measures `main` at `1dc98c9c0f191a7810c0594d680bb829f899884f` after #226,
#227 and #228. It compares v0.28.0
(`a584559a8aabb5601fc5de19b758b7122431f3c5`) and the v0.11.1 anchor
(`0f247a7c81ec4a297f35ccee2bf007344f72ac7e`) on an Intel Xeon Platinum 8573C.

- Artifact: `python-performance-1dc98c9c0f191a7810c0594d680bb829f899884f`.
- `report.json` SHA-256:
  `3e433e8931565dc8760954c8df06d5eef1cd1b16c0c22da372e9f7162daec45f`.

The schema-4 report is release-eligible and retains `review_required`. The
three-request positive control is detected on all 64 warm total median/p95
rows in both rounds. After screening against the identical-binary controls,
94 rows require review (65 against v0.28.0 and 29 against v0.11.1). Against
v0.28.0, 12 of 64 complete-request rows exceed their matched envelope in at
least one round. Four do so in both rounds, all in SMALL-default at 93 facts.
No complete-request row exceeds its envelope against v0.11.1.

| SMALL-default case | Complete-request statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- |
| 93 integers, prepared | median | +3.02% | +2.87% | 1.37% |
| 93 integers, solve | median | +2.51% | +4.14% | 0.35% |
| 93 integers, solve | p95 | +3.36% | +4.75% | 1.32% |
| 93 symbols, solve | median | +4.73% | +2.22% | 1.40% |

Against v0.28.0, median `solve` time increased by 5.77% to 7.60% (about
14–17 µs) in both rounds across all four SMALL-default cases at 93 facts.
The matched null envelopes were 0.29% to 0.63%. The `solve` median also
exceeded its envelope in both rounds in three of the four LARGE-default
cases at 93 facts (+1.39% to +2.46%) and in the SMALL-default prepared case
with seven integers (+2.07% and +1.61%). In SMALL-Release the 93-fact
`solve` medians decreased, mostly by about 5% to 7%. The prepared 93-integer
case had a 23.85% null envelope and measured −5.48% and −15.82%. The
published Python wheels use Release builds.

On 2026-12-17, David Bromberg accepted the observed differences in this
named Intel report for 0.28.1, including the SMALL-default and LARGE-default
`solve` slowdowns listed above and the complete-request slowdowns. The
acceptance applies to the report above and preserves its original
classification.

#### Complementary AMD replay

[Run 50056595205, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/50056595205/attempts/1)
compares v0.28.0 and the squash commits from #226 (`ae3d950`), #227
(`308a247`) and #228 (`1dc98c9`) on one AMD EPYC 9V74 runner. It uses
SMALL-default, the four 93-fact cases, independent samples of identical
binaries and reversed order in each block.

- Artifact: `python-0280-diagnostics-linux-50056595205`.
- `targeted-report.json` SHA-256:
  `2f438ab8ccc288fbce111dadc14e2f6fb0f9a0f83d9ecef49b9e985b8050e7e3`.

The Intel `solve` slowdown did not reproduce on AMD. No complete-request
slowdown exceeded the matching A/A floor and null envelope in both
rounds of any block. For #228 against v0.28.0, the second AMD block's
`93-integer-solve` input median rose by 11.1 and 12.7 µs, its input p95
by 17.3 and 8.9 µs, and its query median by 0.74 and 0.56 µs. These pairs
of exceedances did not recur in the first block. The direct comparison
with #227 does not isolate the input effect. The solver sources are
unchanged. Code placement is a possible explanation for the Intel
observation, and its cause remains undetermined. The AMD replay is
complementary evidence. The Intel report remains the accepted release basis.

## 0.28.0 — 2026-12-17

### Added

- C consumers can call `maelys_datalog_policy_validate_input_facts()` to check
  a batch's predicate names, arities and EDB eligibility against one enabled
  policy before insertion. The check is read-only and allocation-free.
- Python EDB constructors accept `policy_index`, and JavaScript EDB options
  accept `policyIndex`, for append validation. Python
  `MaelysDatalogError.operation` identifies the binding operation when set.

### Changed

- JavaScript and Python reject undeclared predicates, mismatched arities,
  and non-EDB predicates when facts are added to a buffer with a selected
  policy. The sole enabled policy is selected implicitly. For multi-policy
  sets, select the policy when creating the buffer to enable early rejection.
  Buffered facts stay intact when a batch is rejected. Handle these errors at
  append as well as solve. Append vocabulary errors index the supplied batch
  from zero. See the
  [Python migration instructions](bindings/python/README.md#migration-for-validation-at-append)
  and [JavaScript EDB behavior](bindings/javascript/README.md#input-edb-validation).

- Python caches the enabled-policy count per open ruleset, avoiding repeated
  native count calls when creating an EDB (#231).

### Fixed

- JavaScript distinguishes non-finite or fractional numbers from integers
  outside the safe `number` range. Indexed solve diagnostics identify the
  zero-based position within the complete EDB (#229).

### Python performance review — four accepted reports

On 2026-12-16, David confirmed the four named reports below as the performance
basis for this release. He asked to retain run 49912124948 as a complementary
observation. The four original decisions and the reports' classifications
are recorded below.

#### First measurement on `e36ebb4`

[Run 49359237731](https://github.com/maelys-dev/maelys-datalog/actions/runs/49359237731)
measures `main` commit `e36ebb451679cd482df0930c03f010982f8c2e8d` (#231)
against v0.27.1 `b1019f782e15ed95cc6f161dda71a16701c7c753` and the immutable
v0.11.1 anchor `0f247a7c81ec4a297f35ccee2bf007344f72ac7e`.

- Artifact: `python-performance-e36ebb451679cd482df0930c03f010982f8c2e8d`.
- `report.json` SHA-256:
  `8898bc8a09c17a6a8fc0319bbd1a276d22143c18d078b6d62a481fde937bf6c8`.

The schema-4 report is release-eligible and keeps the status
`review_required`. The three-request positive control is detected: all 64 warm
total median/p95 rows are slower in both rounds. The informative v0.11.0
historical control is also detected in this run. It neither replaces the
positive control nor approves the candidate.

The run has 186 raw A/A alert rows: 178 warm and 8 informative cold. After
null screening, 154 rows require review: 105 against v0.27.1 and 49 against
the anchor. Against v0.27.1, 32 of the 64 complete-request rows are a raw
slowdown beyond their null envelope in at least one round, and these 11 in
both:

| Reference | Configuration / case / phase | Statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- | --- |
| v0.27.1 | LARGE-Release/7-integer-solve/total | median | +3.04% | +1.91% | 1.88% |
| v0.27.1 | LARGE-Release/93-integer-solve/total | median | +3.56% | +4.85% | 1.96% |
| v0.27.1 | LARGE-Release/93-integer-solve/total | p95 | +2.91% | +3.71% | 2.41% |
| v0.27.1 | LARGE-Release/93-symbol-prepared/total | median | +3.94% | +2.03% | 1.64% |
| v0.27.1 | LARGE-Release/93-symbol-prepared/total | p95 | +3.50% | +1.80% | 1.29% |
| v0.27.1 | LARGE-default/7-integer-solve/total | p95 | +2.81% | +4.80% | 1.88% |
| v0.27.1 | LARGE-default/93-symbol-prepared/total | p95 | +2.27% | +1.55% | 0.85% |
| v0.27.1 | SMALL-Release/7-integer-solve/total | median | +3.04% | +2.88% | 1.74% |
| v0.27.1 | SMALL-Release/7-symbol-solve/total | median | +3.09% | +3.02% | 3.01% |
| v0.27.1 | SMALL-Release/93-symbol-prepared/total | p95 | +4.01% | +4.18% | 3.74% |
| v0.27.1 | SMALL-default/7-symbol-solve/total | median | +2.61% | +2.28% | 1.43% |

Against the anchor, no complete-request row is beyond its envelope in both
rounds, and one is in a single round.

In the input phase, 41 of the 64 median/p95 rows against v0.27.1 and 22
against the anchor are beyond their envelope in both rounds. Against v0.27.1,
the median rows among them are +1.63% to +8.33% per round, and the Release
complete-request medians are +0.08% to +4.85% per round. The benchmark adds
every fact with `Edb.add_fact`, which now validates the predicate and arity at
append (#230). Phases and totals are sampled in separate loops, so no per-call
cost is derived here.

Four rows against v0.27.1 outside the input phase and the totals are beyond
their envelope in both rounds, by +0.05 to +0.96 µs per round. They are not
attributed:

| Reference | Configuration / case / phase | Statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- | --- |
| v0.27.1 | LARGE-Release/93-symbol-prepared/solve | median | +1.51% | +1.34% | 1.02% |
| v0.27.1 | SMALL-Release/7-symbol-solve/query | p95 | +3.30% | +2.84% | 1.95% |
| v0.27.1 | SMALL-default/7-integer-solve/close | min | +3.26% | +4.15% | 2.73% |
| v0.27.1 | SMALL-default/93-symbol-solve/close | min | +4.90% | +7.21% | 4.22% |

Run 49169874294 measured `3361b419e1725b65843f1f820776578a4343620d` (#230),
before #231 cached the policy count read at EDB creation; its `report.json`
SHA-256 is
`78c1f0ae26099f4aceccd98a33c21e3a7ae56f43692f02ebdd0cad19dfcf784b`. That run
had 13 complete-request rows beyond their envelope in both rounds. Its
LARGE-Release/7-integer-solve/total p95 row (+3.11%, +27.95%) does not recur
here (−0.61%, −0.88%).

David accepted the slowdowns observed in this named report on 2026-12-15,
including the four unattributed phase rows, in exchange for rejecting invalid
facts at append. This is a decision on this report, not an automatic
attribution or a performance guarantee. A later
runtime, binding, build or harness change before the release needs its own
report and review.

#### Second measurement on `026462d`

[Run 49558065311, attempt 2](https://github.com/maelys-dev/maelys-datalog/actions/runs/49558065311/attempts/2)
measures `026462d203bfee4dfd392248d862c9c202d57f44` against the same references.
Only `CHANGELOG.md` differs from `e36ebb4`. The artifact is
`python-performance-026462d203bfee4dfd392248d862c9c202d57f44`, with
`report.json` SHA-256
`9bdba3d93601be4791884c7c9a6ff09dbe4fed0cbdb06ab61428ea481c1c8fc8`.

The schema-4 report is release-eligible and retains `review_required`. The
three-request positive control is detected across all 32 case and build
combinations. After null screening, 138 rows require review, 105 against
v0.27.1 and 33 against v0.11.1. Against v0.27.1, 36 of 64 complete-request
rows trigger review in at least one round and 11 in both. Four of those 11
also triggered in both rounds on `e36ebb4`. In the input phase, 31 of 64 rows
trigger in both rounds, down from 41. Eight first-request alerts against
v0.11.1 remain informative.

Across both rounds, the Release complete-request median increases range from
+0.07% to +7.62% against v0.27.1. The upper end is the SMALL Release case with
93 symbolic facts and a prepared session. Its median increases by +7.62% and
+2.88%, or +29.05 and +11.18 µs. The four previously recorded phase alerts
outside input and total do not repeat in both rounds. Four other phase rows
trigger in both rounds and remain unattributed. They include the SMALL
default query p95 for 93 integer facts against v0.11.1, up +12.42% and
+11.56% (+2.15 and +1.97 µs), while that case's complete-request median is
85.16 and 87.26 µs faster against the same reference.

On 2026-12-16, David also accepted the slowdowns observed in this second
report, including its unattributed phase results. The original review and
the two reports' classifications remain part of the release record.

#### Third measurement on `535f37d4`

[Run 49861175981, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/49861175981/attempts/1)
measures `535f37d4de62b609e3451f67f8ce125155e23da0` against the same references.
Only `CHANGELOG.md` differs from the two earlier measured commits. The artifact
is `python-performance-535f37d4de62b609e3451f67f8ce125155e23da0`, with
`report.json` SHA-256
`966985e4def7343ff2b44d392285bc44cb052939eed9e9ed6f6df8e46605816c`.

The schema-4 report is release-eligible and retains `review_required`. The
three-request positive control is detected across all 32 case and build
combinations. After null screening, 142 rows require review, 100 against
v0.27.1 and 42 against v0.11.1. Against v0.27.1, 34 of 64 complete-request
rows exceed their envelope in at least one round and 18 in both, compared
with 11 in both rounds in each earlier report. The two rows that exceed
their envelope in both rounds of all three reports are the SMALL default
and Release complete-request medians for a fresh solve with seven symbolic
facts. In the input phase, 34 of 64 rows against v0.27.1 exceed their
envelope in both rounds.

Across both rounds, the Release complete-request median increases against
v0.27.1 range from +0.70% to +6.78%. The LARGE Release fresh solve with
93 integer facts increases by +5.84% and +6.78% (+21.0 and +24.2 µs).
Against v0.11.1, two complete-request rows exceed their envelope in at least
one round and one in both. That row is the LARGE Release complete-request
p95 with seven symbolic facts and a prepared session, up +5.87% and +7.02%
(+3.17 and +3.69 µs). The first round narrowly exceeds the matched null
envelope. The two earlier reports measured small decreases on this row.
The cause of the p95 increase remains undetermined.

On 2026-12-16, David accepted the slowdowns observed in this third report,
explicitly including the complete-request p95 against v0.11.1. The earlier
decisions and all three reports' original classifications remain part of
the release record.

#### Fourth measurement on `44bda120`

[Run 49873253204, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/49873253204/attempts/1)
measures `44bda1208c28807155464d3416923ff0f4386fe0` against the same references.
Only `CHANGELOG.md` differs from the three earlier measured commits. This run
used an AMD EPYC 7763 runner. The three earlier runs used Intel Xeon runners.
The artifact is `python-performance-44bda1208c28807155464d3416923ff0f4386fe0`,
with `report.json` SHA-256
`8dd46ea94dd86c4a101d7e2b88c85512e5731ca7edf875f2efa3d3214094653b`.

The schema-4 report is release-eligible and retains `review_required`. The
three-request positive control is detected in all 32 case and build
combinations. The informative v0.11.0 historical control is detected in
fewer than all combinations. After null screening, 132 rows require review,
103 against v0.27.1 and 29 against v0.11.1. Against v0.27.1, 32 of the 64
complete-request rows exceed their envelope in at least one round and 15 in
both. Four of those 15 did not exceed their envelope in both rounds in any
earlier report. One is the LARGE default median with 93 integer facts and a
prepared session, up +5.08% and +2.14% (+41.8 and +17.6 µs). In the input
phase, 31 of 64 rows exceed their envelope in both rounds against v0.27.1.

Against v0.11.1, one complete-request row exceeds its envelope in one round
and none in both. The LARGE Release complete-request p95 with seven symbolic
facts and a prepared session is within its envelope at +0.99% and −1.09%.
Its increases of +5.87% and +7.02% on `535f37d4` remain recorded above.

On 2026-12-16, David accepted the slowdowns observed in this fourth report.
The earlier decisions and all four reports' original classifications remain
part of the release record.

#### Complementary observation on `82f5331d`

[Run 49912124948, attempt 1](https://github.com/maelys-dev/maelys-datalog/actions/runs/49912124948/attempts/1)
measures `82f5331db794e24fb70db0e0eadf2393d6b94569` against the same references.
Only `CHANGELOG.md` differs from the four earlier measured commits. This run
used an Intel Xeon Platinum 8370C runner. The artifact is
`python-performance-82f5331db794e24fb70db0e0eadf2393d6b94569`, with
`report.json` SHA-256
`df8741aa69fc6669bc798a5f666f7d41c5d0084c8ab4637fc1663bda55462e84`.

The schema-4 report is release-eligible and retains `review_required`.
The three-request positive control is detected in all 32 case and build
combinations. After null screening, 145 rows require review, 115 against
v0.27.1 and 30 against v0.11.1. Against v0.27.1, 20 of 64 complete-request
rows exceed their envelope in both rounds. Fourteen of the 20 use 93 facts.
Six did not exceed their envelope in both rounds in any earlier report,
all in the default build mode. In the input phase, 29 of 64 rows exceed
their envelope in both rounds, and the solve phase has six such rows.
Phases and complete requests are measured in separate loops.

Against v0.11.1, no complete-request row exceeds its envelope in both rounds.
The LARGE Release complete-request p95 with seven symbolic facts and a
prepared session is within its envelope at −0.66% and −1.10%. The observation
on `535f37d4` remains in the record above.

David designated this run as a complementary observation. The release
decision covers the four named reports above.

## 0.27.1 — 2026-11-07

### Added

- Python wheels support CPython 3.15. The wheel is `cp310-abi3`, so the same
  file already ran there; its `Requires-Python` stopped below 3.15 and the
  builder refused a 3.15 host. Both bounds now come from
  `tools/python-wheel-build.json`, and a test keeps that list and the CI
  matrix in step.

### Fixed

- The fact builders are tested in C11 and in C23. C23 made `true` and
  `false` bool constants, so `MAELYS_DATALOG_ADD_FACT` turns them into
  BOOLEAN terms there and INTEGER terms in C11; comparisons stay INTEGER and
  `MAELYS_DATALOG_BOOL` means the same in both. The header and README say so,
  and the allocation test no longer assumes C11 under a compiler that
  defaults to C23 (GCC 15).

### Changed

- CI, release, npm and Homebrew workflows run on maelys-release v0.66.0
  (from v0.64.5); the socle asks no product change between the two.

### Python performance review — exception accepted for 0.27.1

[Run 42410695399](https://github.com/maelys-dev/maelys-datalog/actions/runs/42410695399)
measures `main` commit `77f43e5995666a8be7b6dfee77973232255a85f5` (#220, the
commit this release tags) against v0.27.0
`24b16552d7ef566cfc68597f98ed34f37eb57f76` and the immutable v0.11.1 anchor
`0f247a7c81ec4a297f35ccee2bf007344f72ac7e`.

- Artifact: `python-performance-77f43e5995666a8be7b6dfee77973232255a85f5`.
- `report.json` SHA-256:
  `16777bf8ca58c9c63cfcbddaf06ed95e15d61936546ed7786b4159a6c454077b`.

The schema-4 report is release-eligible and keeps the status
`review_required`. The three-request positive control is detected: all 64 warm
total median/p95 rows are slower in both rounds. The informative v0.11.0
historical control is also detected in this run. It neither replaces the
positive control nor approves the candidate.

The run has 63 raw A/A alert rows: 54 warm and 9 informative cold. After null
screening, 25 rows require review: 17 against v0.27.0 and 8 against the
anchor. None against v0.27.0 is a raw slowdown in both rounds beyond its null
envelope. One row against the anchor is:

| Reference | Configuration / case / phase | Statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- | --- |
| v0.11.1 | SMALL-default/93-symbol-prepared/query | p95 | +2.03% | +2.93% | 1.69% |

It is not attributed. Between v0.27.0 and this commit no engine source
changed: the only differences are a comment in `datalog_builders.h` and the
Python README. Per the report's binary digests, the Release shared libraries
of both profiles are byte-identical to v0.27.0's. The CFFI module, which
includes that header, differs in every configuration, and so do the default
builds' shared libraries.

Run 42406928927 measured `00a8783` (#222), whose engine sources are the same.
In that run this row was indeterminate in both rounds (−5.42%, −0.43%). Its
own persistent row, SMALL-Release/7-integer-prepared/input median against
v0.27.0 (+1.76%, +2.06%, envelope 1.69%), does not recur here (+0.60%,
−0.36%). Five totals require review against v0.27.0; each of them exceeds its
envelope in one round only.

David accepted this named report's tradeoff for 0.27.1 publication on
2026-11-07, including the unattributed anchor row. This is a decision on this
report, not an automatic attribution or a performance guarantee.

## 0.27.0 — 2026-10-27

### Added

- Add the C accessor `maelys_datalog_program_rule_variable_name` for borrowed,
  rule-local source spellings, including named aggregate variables. Bounded
  metadata shares source-clause strings across OR alternatives and adds no
  allocations or loading failures. Anonymous, unused and pool-omitted
  names return `NOT_FOUND`; existing identities and explanation formats persist.

- Linux development packages: every release carries
  `libmaelys-datalog-dev` (`.deb`) and `maelys-datalog-devel` (`.rpm`) for
  x86_64 and arm64, with the content of the Homebrew formula in the SMALL
  profile. `scripts/package-linux.sh` builds them reproducibly;
  `tools/check_linux_packages.sh` installs them in Debian, Ubuntu, Fedora and
  Rocky Linux containers and runs a static and a shared consumer.

### Changed

- The repository's technical prose moved out of `docs/`; what remains is
  engaged by `LICENSING.md` (now including `docs/compatibility.md` and the
  aggregate specification) or is data. CI refuses new prose in `docs/`.
- Every CI artifact upload names its retention (at most 14 days), checked by
  `tools/check_artifact_retention.py`. Python performance reports are kept
  7 days and no longer carry `samples.csv`, a flat copy of the samples `raw/`
  already holds; measurements and classifications are unchanged.

### Python performance review — exception accepted for 0.27.0

[Run 40516577907](https://github.com/maelys-dev/maelys-datalog/actions/runs/40516577907)
measures `main` commit `a06e75fe2775128ae2d24dd18277e2440f47425e` (#217, the
last engine change of this release) against v0.26.0
`2a69e8daa937fc80cc2852b35288db18097b94f9` and immutable v0.11.1 anchor
`0f247a7c81ec4a297f35ccee2bf007344f72ac7e`. Artifact:
`python-performance-a06e75fe2775128ae2d24dd18277e2440f47425e`; `report.json`
SHA-256: `5a83e33df7434cdce53987ca2770a54c65b0f8ce26bd1f37540865eb99f0d0e6`.
The schema-4 report is release-eligible and retains `review_required`.
The three-request positive control is detected: 63 of the 64 warm total
median/p95 rows are slower in both rounds (SMALL-Release/93-integer-prepared
total p95 is slower in round one only). The informative v0.11.0 historical
control is not detected in this run; it neither replaces the positive control
nor approves the candidate.

There are 69 raw A/A alert rows: 57 warm and 12 informative cold. After null
screening, 37 rows require review (26 against v0.26.0, 11 against the anchor).
One review row is a raw slowdown in both rounds and exceeds the matching null
envelope in both:

| Reference | Configuration / case / phase | Statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- | --- |
| v0.26.0 | SMALL-Release/93-integer-prepared/close | minimum | +6.43% | +6.43% | 4.64% |

It is not attributed. The only engine change since v0.26.0 is #217, and the
Python binding creates library-owned sessions, whose create/close instruction
count is identical before and after #217 under Callgrind; the larger ruleset
(+15,112 bytes) is a possible, unproven contributor. Five totals require
review, each a slowdown in one round only, including the round-one outliers of
SMALL-default/7-symbol-solve (+79.3% median, +278.0% p95 against v0.26.0) that
the second round does not reproduce.

David accepted this named report's tradeoff for 0.27.0 publication on
2026-10-27, including the unattributed close minimum. This is a decision on
this report, not an automatic attribution or a performance guarantee.

## 0.26.0 — 2026-10-19

### Fixed

- Diagnose invalid aggregate projection/result variables as author safety errors
  (`parser_unsafe_variable`) before the defensive malformed-program guard, with
  the expected aggregate form in the hint.
- Describe stratification cycles neutrally, including cycles through aggregates
  without negation, retaining `policy_not_stratifiable` and its advice.
- Include CAPACITY with the attempted count and named build bound for input
  symbol-count, dictionary-byte and symbol-length exhaustion. Symbol interning
  order, atomic rejection and existing messages remain unchanged.
- Distinguish ordinary rule capacity exhaustion from OR expansion, retaining
  the diagnostic code and `MAX_RULES` section.
- Explain recursive evaluation depth exhaustion and its fixed-point remedy,
  retaining `solve_max_depth` and DEPTH; this is not a rule-loading depth bound.
- Expose explanation failures in Python and JavaScript as caller-facing messages,
  including unknown query symbols and explanation kinds not reserved at prepare.
  Diagnosed preparation fills the message, hint and predicate for failures,
  including `NOT_FOUND` and `UNSUPPORTED`, with existing statuses and code values.

### Changed

- An input-batch symbol exceeding `MAX_STRING_BYTES` now returns
  `PAYLOAD_TOO_LARGE` instead of `INVALID_ARGUMENT`, consistently with the other
  payload capacity failures. Its diagnostic carries the attempted length and
  bound; its existing message is retained.

### Added

- Add `maelys_datalog_result_prepare_explanation_diagnosed` and
  `maelys_datalog_result_explain_text_diagnosed` with an optional caller-owned
  diagnostic as the last parameter. The text variant takes an explanation kind
  for both Why-true and Why-false. Existing functions retain their signatures,
  statuses, storage/lease and allocation contracts. No diagnostic code or
  session/result error cache is added.

### Build

- Adopt maelys-release v0.64.5 for CI, release, npm and Homebrew workflows.
  The socle requests no product adaptation for this version.

### Python performance review — exception accepted for 0.26.0

[Run 39299540820](https://github.com/maelys-dev/maelys-datalog/actions/runs/39299540820)
measures integrated #207 commit `ab6263576a58d01846ec8c54237ca467f47e2554`
against v0.25.0 `0d61a4b848e5a94a0a352124989cd7ae1b672dec` and immutable
v0.11.1 anchor `0f247a7c81ec4a297f35ccee2bf007344f72ac7e`. Artifact:
`python-performance-ab6263576a58d01846ec8c54237ca467f47e2554`; `report.json`
SHA-256: `b1fea5ca535eb2beb9fa7379e7ee6d9065a118c11bef270a0c61cd412f472cab`.
The schema-4 report is release-eligible and retains `review_required`.
The three-request positive control is slower in both rounds for all 32 warm
total scenarios (all 64 median/p95 rows). Both references have independently
sampled, same-path identical-binary null controls, with all 616 matched rows.
The informative v0.11.0 historical control is detected; it does not replace
the positive control or approve the candidate.

There are 58 raw A/A alert rows: 40 warm and 18 informative cold. After null
screening, 26 warm rows require review (20 against v0.25.0, six against the
anchor), including one total. Seven review rows are raw slowdowns in both
rounds. Five exceed the matching null envelope in both rounds:

| Reference | Configuration / case / phase | Statistic | Round 1 | Round 2 | Null envelope |
| --- | --- | --- | --- | --- | --- |
| v0.25.0 | SMALL-Release/7-symbol-solve/solve | median | +5.761% | +5.806% | 5.554% |
| v0.25.0 | SMALL-default/93-integer-solve/solve | median | +2.335% | +3.947% | 0.956% |
| v0.25.0 | SMALL-default/93-symbol-prepared/solve | median | +3.906% | +2.446% | 1.804% |
| v0.25.0 | SMALL-default/93-symbol-solve/solve | median | +2.159% | +2.194% | 0.729% |
| v0.11.1 | SMALL-Release/7-symbol-prepared/input | p95 | +3.612% | +3.101% | 1.744% |

The other two recurrent raw review rows exceed the null envelope only once:
v0.25.0 SMALL-default/93-integer-solve/close minimum +3.356% / +8.921%
(envelope 7.051%), and anchor LARGE-Release/7-integer-prepared/close minimum
+5.855% / +5.741% (5.741%; round two equals the envelope at full precision).
No total is a raw slowdown in both rounds. The sole total requiring review is
v0.25.0 SMALL-default/93-symbol-prepared median +1.872% / +0.464%
(envelope 0.714%), exceeding it in round one only. Two other raw total alerts
remain unresolved against their null controls; none is discarded.

Cold rows are informative, not screened release triggers. Against v0.25.0,
SMALL Release/default 7-symbol-solve cold medians are +14.607% / +12.542%
and +12.393% / +12.930%; cold p95 and prepared-call alerts remain in the
original report. These observations have no established causal attribution.

The descriptive null cross-check has 268 matched warm statistics per direction:
base-null against anchor envelope alerts on 19 / 8 rows in rounds one / two
(one recurrent), and anchor-null against base envelope on 18 / 29 (two
recurrent). Candidate alerts on that same population are 10 / 11 and 5 / 2,
respectively. There are 16 / 32 unmatched warm statistics; they remain outside
the cross-check, not outside the original review. These are descriptive counts,
not false-positive estimates, a tolerance, or a subtraction from candidate
alerts. Separate observer/storage controls retain their own observations,
including recurrent telemetry-control slowdowns; no timings are normalized.

An offline audit verifies all 256 retained installed-file hashes, four harness
hashes and reproduces all candidate, positive, historical and null comparison
rows from 3,377,136 archived sample values. The earlier deterministic checks
retain 67 make-check executables, allocation guards and installed-SDK binding
contracts in both profiles; they do not establish equal timing. Since the
measured runtime commit, #208 changes only generated workflow references to
the socle, and this PR changes documentation; neither substitutes a new binary
measurement. No new instruction-count evidence or native cause is claimed.
David explicitly accepts this report as an exception for 0.26.0: 26 review
rows, seven recurrent raw slowdowns, including SMALL-Release/7-symbol-solve
solve median +5.761% / +5.806%, and no recurrent total. All five recurrent
null-envelope exceedances and all other observations above remain preserved.
David supplies Callgrind counts for the 93-symbol fixture in both size profiles:
+11 instructions per request with a new session and +2 with a reused session,
on approximately 1.14 million instructions. These are small nonzero scoped
instruction differences, not evidence of equal cycles or an established layout
cause for the timing alerts, including the separate 7-symbol case. David's
acceptance authorizes proceeding with this unresolved timing evidence; no
additional causal attribution is made.

## 0.25.0 — 2026-10-18

### Fixed

- Distinguish a negation cycle from finite stratification exceeding four strata,
  retaining `policy_not_stratifiable`. Report a cycle predicate, or the required
  stratum count in CAPACITY (`MAX_STRATA`, appended limit ID 26) and DEPTH.
  Four stacked negations require five strata and are the first refused chain.
- Report arithmetic overflow distinctly from mixed comparison kinds and ordering
  on symbols, retaining `solve_comparison_type_error`, its operator and kinds,
  without a capacity section for overflow. Clarify the historical anonymous
  variable diagnostic code's comparison, arithmetic and `not(...)` contexts,
  and explain why a standalone boolean constant is not a body literal; parsing
  rules and existing diagnostic code values remain unchanged.

- Correct the aggregate specification: a named variable is identified by its
  complete, case-sensitive name within each rule, as implemented since 0.24.0.

### Added

- Add `maelys_datalog_policy_reads_predicate` and Python `reads_predicate` /
  JavaScript `readsPredicate`: cached, per-policy structural reads from positive
  and negated body atoms and all aggregate sources, without a native allocation
  or session. Comparisons, filters, rule heads and compiled facts do not count.
  Unknown constructions conservatively read every name/arity pair in the
  registry; unknown registry pairs return false. The cache increases
  `maelys_datalog_policy_storage_requirements`; callers must re-read the required
  size and alignment before supplying storage. The native accessor's allocation
  guarantee does not cover Python or JavaScript conversions.

### Python performance review — exception accepted for 0.25.0

[Run 39156330444](https://github.com/maelys-dev/maelys-datalog/actions/runs/39156330444)
measures integrated #200/#201 commit `e5b5f09198fa927b3f70aea609666bc5f15673d6`
against v0.24.0 `f164ab32483ac95eb0f70a7fc669d3b4c8f20d7c` and immutable
v0.11.1 anchor `0f247a7c81ec4a297f35ccee2bf007344f72ac7e`. The artifact is
`python-performance-e5b5f09198fa927b3f70aea609666bc5f15673d6`; `report.json`
SHA-256 is `7aea8b59c7b1bcc9e6697c98df80f70adc8f55648173d21c8a2c2a727214c1d3`.
The schema-4 report retains `review_required`. The three-request positive
control is detected in both rounds for every warm total (all 64 median/p95
rows). Same-path identical-binary null controls use independent samples for
both references; their 612 matched warm rows are preserved.

There are 78 raw A/A alert rows (69 warm, nine informative cold), and 43 warm
rows require review after null screening: 27 against v0.24.0 and 16 against
the anchor, including 18 total-time rows. Five review rows are raw slowdowns
in both rounds. Two exceed the matched null envelope in both rounds, both
against v0.24.0 in SMALL-default/93-symbol-prepared: solve median +2.413% /
+1.953% (null envelope 0.938%), and total p95 +1.431% / +1.278% (1.186%).
Three other recurrent raw review rows exceed the envelope in only one round:
LARGE-Release/93-symbol-solve solve median and p95, and
SMALL-Release/7-integer-solve total p95. All original alerts remain preserved.
David explicitly accepts this report as an exception for 0.25.0. The
LARGE-Release/93-symbol-solve median changes by +2.704% and +14.273% across
the two rounds; this variation does not establish a native cause. David's
Callgrind counts for the 93-symbol fixture are identical between `f164ab3`
and `e5b5f09` in both profiles: SMALL 1,140,650 solve / 1,117,963 prepared,
and LARGE 1,141,525 solve / 1,118,325 prepared instructions per request.
These supplied, scoped software counts do not establish equal cycles or
erase the timing observations. No native cause is established and no
further attribution is made. The empirical null envelope is not a
confidence bound. The recurrent total p95 above remains part of the record.
The later #204 change is documentation only.

## 0.24.0 — 2026-10-18

### Fixed

- Identify named source variables by their complete, case-sensitive name within
  each rule, rather than silently aliasing names with the same initial letter
  (`U`/`Ux`, `G1`/`G2`). Up to 26 distinct names are accepted; the next name
  reports CAPACITY with `MAX_RULE_VARIABLES`, observed count 27 and limit 26.
  Single-letter variables retain their historical slots and anonymous variables
  retain their separate slots. The policy-set fingerprint (`policy_fingerprint`,
  source authority) is unchanged for every policy with unchanged source and
  manifest. The program fingerprint (`program_fingerprint`) and execution
  fingerprint (`session_execution_fingerprint`) are unchanged for single-letter
  and anonymous variables; they can change for longer names under the corrected
  mapping. Policies using longer names can derive more facts than before.

### Python performance review — exception accepted for 0.24.0

[Run 39141827494](https://github.com/maelys-dev/maelys-datalog/actions/runs/39141827494)
measures merged #198 commit `1a3830781b64c96375f73eaa14f455c156fdc5fb`
against v0.23.1 `f1632b5e39ea2f3e85d743fa260736ae884af7c0` and immutable
v0.11.1 anchor `0f247a7c81ec4a297f35ccee2bf007344f72ac7e`. The artifact is
`python-performance-1a3830781b64c96375f73eaa14f455c156fdc5fb`; its `report.json`
SHA-256 is `1d870ef7baa5ecadf90b19f04678a18b7795af31913ac8995f90d2b284ce8335`.
The three-request positive control is detected in every case/configuration.
The report retains `review_required`: 45 rows require review, including eight
recurrent raw slowdowns among the review rows, three of them in Release solve
measurements. Six rows exceed the matched null envelope in both rounds. All original observations remain preserved.

David explicitly accepts this exception for 0.24.0 with #198 alone. His
Callgrind measurement of the 93-symbol fixture with long variable names gives
identical instruction counts between `f1632b5` and `1a38307`: 1,140,650 per
solve request and 1,117,963 per prepared request. No native cause is established;
these scoped software counts do not establish equal cycles or erase the timing
observations. This decision does not cover the diagnostic or predicate-read
changes planned for 0.25.0, which require a named integrated Python report and
maintainer decision of their own.

## 0.23.1 — 2026-10-16

### Fixed

- Restore structured capacity diagnostics for a direct policy fact beyond
  `MAX_RULE_FACTS`: report the parser location, attempted count and bound,
  with append-only budget identifier `MAX_RULE_FACTS` (25), also available
  through `maelys_datalog_limit_get()` and `maelys_datalog_limit_name()`.
  This completes the capacity diagnostic contract on the
  [compatibility page](docs/compatibility.md); existing diagnostic codes are unchanged.

### Changed

- Retry publication of the `libmaelys-datalog` Homebrew formula with socle
  v0.64.4, adopted in #194. The 0.23.0 publication stopped at the bottle builds
  with `TapFormulaAmbiguityError`: a socle defect made the staging and public
  formulas ambiguous during Homebrew's install-linkage correction. Socle
  v0.64.4 fixes this workflow defect; 0.23.1 publishes the formula from its
  own release. The v0.23.0 tag and release remain unchanged and are not replayed.

### Python performance review — exception accepted for 0.23.1

The complete Python lifecycle report measures signed candidate commit
`256d744a5838c582eb334e5a7559051e2ffc52b8` against published v0.23.0
`d72815d59351ff599516f426852f68a24e90d00f` and immutable v0.11.1 anchor
`0f247a7c81ec4a297f35ccee2bf007344f72ac7e` in
[run 38806853997](https://github.com/maelys-dev/maelys-datalog/actions/runs/38806853997).
The `report.json` SHA-256 is
`ecdb0091f03d2978dc5f0a61a6a5bd0f511b8b5d588c01dc66e2577687d7c87d`. Schema 4 covers SMALL/LARGE, default/Release,
501 warm samples and 31 cold first requests, with independent identical-binary
null controls and the fixed three-request positive control. The positive
control detects the injected cost in both rounds of every case/configuration;
`release_eligible` is true. The informative historical v0.11.0 control is not
detected everywhere and is not presented as a validated release control.

Independent offline verification checks 256 binary/SDK hashes, four harness
hashes, 11,424 raw records, output digests and telemetry completeness, and
recomputes all 597 candidate rows, 597 null rows, control results and the
unchanged descriptive null cross-screening.

Status: **review_required**. Of 145 raw A/A alert rows, 135 are warm and ten
are informative cold rows. After matched-null screening, 83 warm rows require
review (62 against v0.23.0, 21 against the anchor); 63 warm rows are not
distinguished from their null envelope in at least one round. These categories
can overlap. Twenty-two warm rows are A/A-slower in both rounds, of which 18
require review in at least one round and seven exceed the matched null in
both rounds. All seven compare against v0.23.0:

| Configuration / scenario / phase | Statistic | A/A floor | Null envelope | Round 1 | Round 2 |
|---|---|---:|---:|---:|---:|
| LARGE-default/7-integer-solve/solve | median | 5.57% | 5.57% | +7.18% | +5.96% |
| LARGE-default/7-symbol-prepared/solve | min | 1.78% | 1.78% | +3.04% | +2.52% |
| LARGE-default/7-symbol-solve/solve | median | 0.54% | 2.55% | +7.68% | +7.26% |
| LARGE-default/7-symbol-solve/solve | p95 | 0.43% | 2.54% | +5.10% | +5.22% |
| LARGE-default/93-symbol-solve/solve | median | 2.39% | 2.80% | +4.99% | +2.93% |
| SMALL-Release/93-symbol-prepared/input | median | 2.23% | 2.23% | +2.48% | +6.76% |
| SMALL-Release/93-symbol-prepared/input | p95 | 1.47% | 1.47% | +2.42% | +7.99% |

Five recurring matched-null alerts are in default builds and two are in
SMALL-Release `93-symbol-prepared/input` (median and p95). There are 17 total
rows requiring review in at least one round (14 base, three anchor), but no
total exceeds its matched null in both rounds. Three review-required total
rows are A/A-slower twice while only one round exceeds the null: base
LARGE-Release `93-symbol-prepared/total` p95 (+4.67%, +56.71%), and base
SMALL-default `7-integer-solve/total` median (+6.29%, +2.94%) and p95
(+5.55%, +65.65%). These observations are retained. There are 145 rows
classified faster in both rounds; they do not cancel slower rows.

The original report retains all rows, cold observations, separate observer
and storage controls, and both directions of descriptive null cross-screening
including unmatched statistics. Those controls neither subtract alerts nor
change review status. A/A floors and the empirical null envelope are not
confidence bounds, universal tolerances or causal evidence. The positive
control certifies detection of its coarse injected cost, not smaller gaps.
Phase samples cannot be paired by index with separately measured totals.
No samples are filtered or normalized. The extra direct-fact diagnostic work
is on a parser refusal path, absent from the measured requests; that inspection
does not prove equal cycles or identify the cause of any timing alert.
David independently reports Callgrind counts on the ordinary SMALL
93-symbol path that are identical between `d72815d` and `256d744`: 1,140,650
instructions for convenience solve and 1,117,963 for prepared solve. The
change in #195 affects policy loading only. These scoped software counts
support the maintainer's finding of no native cause identified; they do not
establish equal cycles or explain any measured timing alert.

**Maintainer decision — accepted by David on 2026-10-16 for 0.23.1.**
David accepts the exception for this named report: 83 review rows, 18
A/A-recurrent review rows, including the two Release input statistics on
SMALL-Release/93-symbol-prepared, with no total recurring beyond its matched
null envelope. The remaining five twice-beyond-null rows are in default
builds. The refusal-path scope and the identical scoped Callgrind counts
above inform that decision. No further cause is attributed to the recurring
or single-round alerts. The report retains `review_required` and all
observations unchanged; its limits are accepted, not erased. David authorizes
the 0.23.1 release ceremony and personally approves its publication gate.

## 0.23.0 — 2026-10-15

### Fixed

- Restore the structured capacity diagnostic contract described in the
  [compatibility page](docs/compatibility.md): identify the violated budget
  independently of its numeric value, including parser/lexer bounds, rejected
  input batches and effective session quotas. Existing diagnostic codes and
  messages are unchanged. Capacity diagnostics include the attempted count and
  the effective bound, including supplied arena bytes and execution-byte caps.

### Added

- `maelys_datalog_limit_name()` returns the stable name of a budget dimension,
  or `NULL` for an unknown identifier. Structured Python diagnostics expose
  `limit_kind` and `limit_name`; JavaScript capacity diagnostics expose `kind`
  and `name` in both native and WASM runtimes.
- Append budget identifiers without renumbering existing values:
  `MAX_RULE_VARIABLES` (15), `MAX_ARITH_EXPR_NODES` (16),
  `MAX_ARITH_EXPR_DEPTH` (17), `MAX_FILTER_PATTERN_BYTES` (18),
  `MAX_FILTER_PROGRAMS` (19), `FILTER_PATTERN_POOL_BYTES` (20),
  `MAX_FILTER_EVALUATIONS` (21), `MAX_FILTER_COST_UNITS` (22),
  `SESSION_ARENA_BYTES` (23) and `EXECUTION_BYTES` (24). The last two identify
  session-specific dimensions: `limit_get()` returns `UNSUPPORTED`, and the
  diagnostic carries the effective bound. Public record layouts are unchanged.

### Changed

- Unknown budget identifiers passed to `maelys_datalog_limit_get()` now return
  `INVALID_ARGUMENT` instead of `UNSUPPORTED`, distinguishing them from known
  dimensions whose bounds are session-specific. The output remains unchanged
  on failure.
- Name the parameters of public C prototypes and harmonize 25 existing names,
  including `out_capacity` → `capacity` for capacities passed by value, without
  changing the ABI or behavior.

### Python performance review — exception accepted for 0.23.0

The complete Python lifecycle report measures signed main commit
`8b9624a4c9cc7f9b37020433dc9bb881a0fb1746` against published v0.22.0
`e17fdc16cf4a5064b0c2686465f1ba837608c1b9` and immutable v0.11.1 anchor
`0f247a7c81ec4a297f35ccee2bf007344f72ac7e` in
[run 38750945944](https://github.com/maelys-dev/maelys-datalog/actions/runs/38750945944).
The `report.json` SHA-256 is
`c59db9c6a847201aa3820b464a9707e3df3a5fca99a11989d01bb526ef5aab3c`.
Schema 4 covers SMALL/LARGE, default/Release, 501 warm samples and 31 cold
requests per cold case. The report is `review_required`; `release_eligible: true`
means that the evidence is eligible for review, not that performance is approved.

The injected three-request positive control is detected in every case and
configuration. Matching independent identical-binary null controls are complete;
the historical v0.11.0 control remains informative and is not detected everywhere.
The four harness hashes and 256 binary/SDK file hashes match. Rebuilding the
statistics from 11,424 raw records reproduces all 616 candidate rows, 616 null
rows and the positive/historical controls exactly, with telemetry and output
checks passing.

Of 616 candidate statistic rows, 73 have a raw A/A slowdown in at least one
round (61 warm, 12 informative cold). After the matched null screening, 34 warm
rows require review: 24 versus v0.22.0 and 10 versus the anchor. There are 28
warm rows not distinguished from the null in at least one round; this category
can overlap rows requiring review in the other round and is not a subtraction.
All raw classifications and cold observations remain in the run artifact.

Among the 34 review rows, four are slower than their A/A floor in both rounds,
all in default (unoptimized) configurations. Three also exceed the matched null
envelope in both rounds,
all versus v0.22.0 on `LARGE-default/93-symbol-prepared`:

| Phase / statistic | Round 1 | Round 2 | A/A floor | Null envelope |
|---|---:|---:|---:|---:|
| close / minimum | +9.58% | +4.71% | 3.68% | 4.47% |
| input / median | +2.05% | +1.54% | 1.36% | 1.38% |
| input / p95 | +3.24% | +2.62% | 1.39% | 1.26% |

The fourth A/A-recurrent review row is `SMALL-default/93-integer-prepared/close`
(minimum): +6.38% / +10.73%, A/A floor 4.44%, null envelope 8.70%; only round 2
is beyond the null envelope. There are 225 candidate rows classified faster
in both rounds; these correlated rows are not independent performance wins.

No complete-request total is beyond the null envelope in both rounds. Five
total-statistic rows require review in one round (three versus v0.22.0, two
versus the anchor); the largest is a SMALL-default/7-symbol-solve total p95
at +12.15% in round 2. Phase outliers also remain visible, including a
LARGE-default/7-integer-prepared solve p95 at +49.07% in round 2.

Separate observer/storage controls remain separate: observer raw alerts are
4/4 for the base and 2/4 for the candidate, storage raw alerts 1/4 and 2/4,
respectively. No sample is filtered or latency-normalized with this telemetry;
separate phase and total loops are not paired. Neither timing classifications
nor a matched null envelope identify a specific engine, allocator or placement
mechanism. This run alone does not establish an absence of regressions.

Maintainer decision, 2026-10-15: **David accepts the exception for 0.23.0**
for this exact report, including the 34 review rows, four A/A-recurrent rows
(all default), 225 faster-in-both-rounds rows and no recurrent total alert.
The capacity-diagnostic paths added by #191 execute on refusal, which is absent
from these measured scenarios; no native Release cause is identified from that
change. This scope observation does not attribute a cause to the recurrent
lines or erase any isolated alert. David authorized the release ceremony and
will validate the publication environment himself.

## 0.22.0 — 2026-10-08

This version carries the compatibility freeze for the existing 0.x public
contract. It does not declare a 1.0.0 release. The freeze declaration takes
effect only upon explicit approval and publication of 0.22.0.

### Changed

- Python owner references are internal: `Ruleset.engine` becomes `_engine`,
  and `Edb.ruleset`, `Session.ruleset` and `SolveResult.ruleset` become `_ruleset`.
  No aliases retain these former bookkeeping attributes; constructor parameters
  and public operation signatures are unchanged. This pre-freeze correction is
  included in the frozen Python surface.

- Return `INVALID_STATE` consistently from policy accessors and session creation
  after a caller-owned policy handle has been freed while its storage remains
  addressable. Previously `policy_id` and `policy_stat_get` could report
  `NOT_FOUND` after the storage was cleared. Live empty policy sets remain
  valid; freed engine-owned pointers remain invalid.

### Added

- Homebrew formula `libmaelys-datalog`, separate from the `maelys-datalog` CLI
  formula, installing the engine libraries, all eleven public C headers and
  the new `maelys-datalog.pc` installation metadata. Its smoke test compiles an
  installed consumer using pkg-config and runs on each poured release bottle.
- A checked temporal quota consumer example, complete SMALL/LARGE storage
  inventory and current session/snapshot/delta guide. Document the FIFO
  retention and authorization boundaries; the full-window refusal mode remains
  a proposal, not an implemented feature.

### Build

- Re-adopt maelys-release v0.63.1. The generated tap job publishes the library
  formula and macOS bottles independently of the CLI formula; the v0.62.3
  poured-bottle test must succeed before tap publication. No dependency-checkout
  script migration is needed in this repository. Remove the obsolete direct tap
  updater that targeted the CLI formula.

### Python performance review — two accepted reports

The complete Python lifecycle report measures signed candidate commit
`5f668293241a0070202b06f177d2c87ea2318f2e` against v0.21.0 commit
`9630f591637c7046ec73996458e1ba282194e32c` and immutable v0.11.1 anchor
`0f247a7c81ec4a297f35ccee2bf007344f72ac7e` in
[run 37117072226](https://github.com/maelys-dev/maelys-datalog/actions/runs/37117072226).
The `report.json` SHA-256 is
`52c665d83721e424aca787487852ca8ab690446643d6152560d851ea97d763d1`.
The report status is `review_required`; its machine field `release_eligible: true`
is not maintainer approval.

The injected three-request positive control is detected in every case and
configuration. The informative historical v0.11.0 quickstart control is not
detected. Of 597 candidate statistic rows, 54 require review (37 versus the
published base, 17 versus the anchor); 30 warm rows are not distinguished from
the matched null envelope in at least one round, and 15 cold rows above the
original A/A floor are informative only. Of the 54 review rows, 52 exceed the
matched null envelope in one round only. Two exceed it in both rounds, both
against the anchor: LARGE Release, 7-symbol prepared close minimum (+6.67%,
+9.11%; null envelope 4.41%), and LARGE default, 7-integer prepared total p95
(+191.75%, +12.11%; null envelope 6.09%). The large single-round p95 is retained
as an alert; no mechanism is attributed. A/A and null envelopes are observations,
not confidence bounds or universal tolerances. Cold requests are informative
only, and the report's raw classifications remain unchanged.

**David's decision, 2026-10-08: exception accepted for this named report.**
All alerts, including the two recurring anchor observations, remain recorded
without a new causal attribution or changed classification. This acceptance
covers measured commit `5f668293241a0070202b06f177d2c87ea2318f2e`; it does not
silently cover the later Python ownership changes in #184. Their integrated
report and decision are recorded separately in the release review.
David separately accepted the integrated binding report on 2026-10-08:
[run 37511650103](https://github.com/maelys-dev/maelys-datalog/actions/runs/37511650103),
measured commit `0e35275815ae73ac7f1467fd535addcc68993098`, `report.json` SHA-256
`ce05e026eb92d6b36e6bcd60434754d170fed6e11dc9c1da268c6e097e6e013b`.
All 41 review rows remain, including four beyond the matching null in both
rounds: input p95 +2.64%/+2.00%, input median +4.33%/+2.05%, input p95
+4.55%/+2.18%, and solve median +0.36%/+0.24%. No total statistic is recurring
beyond the null; one-round total alerts are retained. The acceptance rationale
is #184's attribute-only rename: compiled binding code matches after
normalizing the two owner names, with no native runtime change. This establishes
no added code work, not equal timings; the recurring observations remain
unattributed. The release review
records the configurations, envelopes and independent comparison scope.

The freeze review
records the broader evidence and compatibility boundaries.

## 0.21.0 — 2026-10-03

### Added

- Document compatibility boundaries for the freeze, independently of a major
  version number: current four-term record families, explicit rejection of
  unknown capabilities, checked inspection statuses, separately negotiated
  provider ABIs and caller-owned storage/lifetime contracts.

### Changed

- A live empty manifest policy set now returns `OK` and zero from
  `maelys_datalog_policy_count`, and `OK` with a deterministic v1 set fingerprint
  from `maelys_datalog_policy_fingerprint`. Previously both returned
  `INVALID_STATE` despite a successful load and a valid, releasable handle.
  Python and JavaScript expose these empty sets without raising an error.
  Released handles remain invalid; existing nonempty-set fingerprints do not
  change.

- Compact internal fact records from 72 to 40 naturally aligned bytes, with
  canonical inactive terms and explicit aggregate-premise metadata. Public
  value/fact/view/IR records, compiled rules, backend ABIs and program/execution
  fingerprints retain their representations. Caller-owned storage users query
  the actual SDK requirements and alignment rather than assuming private sizes.

### Validation and performance review

- David accepted the documented Python exception on 2026-10-03 for signed
  measured commit `9e2c47af71bd175ab3303b43701edd824adb41df` in
  [run 37092737587](https://github.com/maelys-dev/maelys-datalog/actions/runs/37092737587).
  Its `report.json` SHA-256 is
  `bf458d20b51a04366ff9da60dc1a18213a5b0aa73710df08686f205d8b8b9cf7`.
  The report remains `review_required`. Twelve base-reference statistics exceed
  the matching null envelope in both rounds, all in default builds; six solve
  medians range from +1.34% to +5.44%. Raw alerts, including a Release p95 not
  distinguished from its null in the second round, remain preserved. The
  release review records the decision,
  measured scope, controls and distinction between raw and screened statistics.
  This accepts that named report, not an automatic attribution or publication.

- The combined-runtime report for commit
  `0108bd640d14e885f2b76048bdbd22f341f5775a` in
  [run 37097581473](https://github.com/maelys-dev/maelys-datalog/actions/runs/37097581473)
  has SHA-256 `20a5ef8687070003da10c057402a3cbff3ebe3183d17f4e662875c13079528fa`.
  Its positive control passes; nine base-reference statistics exceed their
  matching null envelope in both rounds, including a SMALL/default complete
  request p95 of +35.72%/+5.96%. The report remains `review_required` and its
  David explicitly accepted this named report and its documented limits on
  2026-10-03 and authorized the release ceremony. No causal attribution is made.

## 0.20.0 — 2026-10-02

### Added

- Add `maelys_datalog_policy_id()` to read an enabled policy's identifier
  directly from a loaded policy handle, without creating a session or
  allocating storage. The returned identifier is borrowed for the handle's
  lifetime.
- Program inspection can count and enumerate effectively admitted queries with
  `maelys_datalog_program_query_count` and `maelys_datalog_program_query` in
  `datalog_program.h`. The read-only, allocation-free views apply both the
  predicate's QUERY flag and any manifest whitelist, including an empty list.
  They describe query authorization, independently of derived facts, without
  changing program fingerprints or backend ABIs.

### Fixed

- Release policy handles loaded from manifests whose entries are all disabled.
  Liveness is checked by the reference count rather than the number of enabled
  policies, so successful empty loads no longer leak their policy allocation.
  File, buffer and historical text loaders keep their existing return values;
  caller-owned storage can still be released, reused and protected from a
  second release while its memory remains valid.

### Validation and performance review

- The complete Python performance report
  measures signed commit `88f085343c956b34a3c66b9750858fec6b987c41` in
  [run 37056424298](https://github.com/maelys-dev/maelys-datalog/actions/runs/37056424298).
  Its `report.json` SHA-256 is
  `63a1ae5970a74f784ccd55b8dc8b474b5c12558b183ac3213f3676d13f241779`.
  The report is `review_required`: 48 of 605 statistic rows require review
  (40 against v0.19.0 and eight against the immutable v0.11.1 anchor), including
  nine complete-request statistics. Twenty warm rows are not distinguished
  from the matching null envelope in at least one round; ten cold rows above
  their A/A floor remain informative only. The injected positive control and
  historical v0.11.0 control are detected. The report metadata says
  `release_eligible`. David authorized the 0.20.0 cut on 2026-10-02 after
  reviewing this report. All `review_required` classifications and limitations
  are preserved; this authorizes the cut stage only, not tagging or publication.

## 0.19.0 — 2026-10-02

### Added

- Optional caller-backed allocation service for external ABI 6/7 providers,
  negotiated explicitly with BACKEND_ELASTIC and CALLER_ALLOCATOR. The host
  enforces a finite per-session byte cap over fixed reservations and outstanding
  blocks, exposes read-only accounting, and restores provisional ownership on
  rejection. Inspection is side-effect free; acquisition failure is sticky.
  Commit makes no allocator calls and accepted cleanup releases superseded
  blocks. Both window banks require equal caps but retain independent charges.
- Public bounded conformance provider and separately compiled installed-SDK
  compatibility tests, including strict abort, output growth on negative expiry,
  result/explanation leases and allocation-failure injection. The reference
  provider and default sessions remain FIXED; host quotas do not grow. ABI 5,
  realloc, uncapped allocation, over-alignment and Python/JavaScript allocator
  configuration are unsupported. No new backend ABI is introduced.

The allocator contract remains corrigible before a compatibility freeze. An
independent consumer prototype against the installed SDK is still required;
public conformance does not qualify the private backend. Instruction evidence
and the complete Python lifecycle report are separate evidence, reviewed below.

The [hosted instruction evidence](https://github.com/maelys-dev/maelys-datalog/actions/runs/36982088120)
for `0d1688e` has 176 scoped regions and 120 exact repeated comparisons. The
ordinary 93-symbol native path adds 25/32 Ir per prepared request (LARGE/SMALL)
and 45/52 in convenience mode, fully localized by function. These are nonzero
software costs, not latency or Python results; see
`docs/backend-allocation-evidence.md` for the report digest and limitations.

### Validation and performance review

- The four allocator PRs (#165–#168) qualify the amended contract, service,
  real-window rollback and complete-operation software counts. Service and
  window mutation suites kill twelve and six rebuilt mutants, respectively,
  in both profiles under ASan/UBSan. Installed old/new callers and ABI 6/7
  providers are compiled separately. The final reviewed tree is
  `9d2ba267ea32ef07cda3b9918ce9b1945c29f325`; its runtime, SDK, bindings,
  build and measurement harness match measured signed
  `0d1688e74abbcba2c9c55ec5fdee3394c9f7fa71`.
- David explicitly accepted the complete [Python report 36982091628](https://github.com/maelys-dev/maelys-datalog/actions/runs/36982091628)
  for 0.19.0 on 2026-10-02 and authorized publication after checks and the
  release gate. The measured commit is `0d1688e74abbcba2c9c55ec5fdee3394c9f7fa71`;
  report SHA-256: `f164100cff19574ced46bace7787aa80e66da3d077dc597fc3aa07a66518410c`.
  Both profiles and build modes pass the positive control in both rounds;
  independent null controls are complete. Offline verification covers 11,424
  process records, 3,377,136 CSV samples and 248 installed file hashes and
  reproduces all classifications. The report remains `review_required`: 30
  warm rows against v0.18.0 and nine against the immutable v0.11.1 anchor,
  including six and one complete-request statistics. No complete-request
  alert exceeds its matching null envelope in both rounds. Twelve cold
  alerts remain informative; no observation is discarded.
- The sole recurring warm phase against v0.18.0 is SMALL/Release,
  93-integer convenience `close`, minimum +5.2848%/+3.6079%, against a
  2.9727% A/A floor and 3.5424% null envelope. David accepts this
  microsecond-scale phase observation and the report's remaining limits.
  The native FIXED path **adds**, rather than saves, 25/32 instructions per
  prepared request (LARGE/SMALL) and 45/52 in convenience mode. This corrects
  the direction and range in the authorization's summary without changing
  its acceptance. The binding runtime is unchanged; small software-count
  differences do not establish equal cycles or attribute the timing alerts
  to placement, the runner or a particular engine mechanism. No precompiled
  wheel performance is claimed. See `docs/validation/v0.19-release-review.md`.

## 0.18.0 — 2026-10-01

This release reorganizes the installed C SDK include paths. Consumer API 2,
program ABI 2 and backend ABIs 5/6/7 retain their declarations and contracts;
source consumers must migrate the retired includes before rebuilding. See
`docs/sdk-headers.md` for the complete map. The optional allocation service is
still a proposal: its future caller descriptor belongs in `datalog_resources.h`
and its provider service in `datalog_backend.h`.

### Changed

- Organize eleven installed headers by audience: applications, extension
  integrators and component authors. Absorb `datalog_details.h` into the
  facade; replace `datalog_transactions.h` with `datalog_inputs.h`; split
  `datalog_advanced.h` into the existing resource/program headers and the new
  explanation/frontend headers; consolidate ABI 5/6/7 provider declarations
  in `datalog_backend.h`. All four old paths are removed without forwarding
  shims. Integrators use incomplete descriptor types; only provider headers
  define them. C++ descriptor type linkage is preserved. Both manifest text
  and buffer loaders remain because their validation profiles differ.
- Deliver per-bank input deltas to ABI 7 providers from both window adapters,
  calculated against the candidate session's own committed base. Facts still
  supported by static EDB or another event remain present. Alternation,
  expiration, failed operations and retry preserve bases and leases. ABI 5/6
  providers still receive snapshots. Full host snapshot materialization and
  full provider result emission remain; no public API/ABI or allocator change.

### Added

- Precompiled Python wheels as GitHub Release assets for Linux x86_64/ARM64
  (glibc 2.28+) and macOS ARM64 (13.0+), installable with pip from an asset URL
  or file. One stable-ABI wheel per platform supports GIL CPython 3.10–3.14 and
  embeds SMALL and LARGE Release/PIC engines, with SMALL selected by default.
  The existing Python facade is unchanged; source builds keep their installed
  shared-SDK path. No compiler or separate SDK is needed for wheel installation;
  CFFI remains a runtime dependency. Both profiles are installed and tested,
  symbols and ABI audited, and wheel bytes covered by target receipts,
  SHA256SUMS and provenance. No PyPI channel or historical release modification.
  This packaging change does not establish a performance gain or reuse a prior
  Python release decision for the new binary configuration.


### Validation and performance review

- Header reorganization [#162](https://github.com/maelys-dev/maelys-datalog/pull/162)
  was qualified on signed `8593027451cb06538e392e61c0c47f77431436fc`
  with 46/46 checks in [run 36901094831](https://github.com/maelys-dev/maelys-datalog/actions/runs/36901094831).
  Signed squash `a279e6a30b186b1bc9071a225dc15e341d59a51d` has the identical
  complete tree. Comparison preserves 230 declarations, 115 macro names,
  45 public record layouts and six C++ type linkage names; 48 independently
  compiled ABI 5/6/7 combinations pass. Native code-section bytes and all 365
  exports match the pre-header base on the measured macOS ARM64 toolchain in
  both profiles. This target-specific equality is not a latency guarantee.
  Installed C/C++ consumers, bindings, archives and downstream migration were
  replayed; see #162 for the separate window packet-test migration and the
  downstream LARGE versus configured-capacity SMALL coverage.
- The window [instruction campaign 36883123610](https://github.com/maelys-dev/maelys-datalog/actions/runs/36883123610)
  measures 96 revision comparisons: 48 lower, 32 higher and 16 identical total
  Ir counts. Rolling windows, shared support and expiry/replenishment decrease
  by 9.62–41.03%; static replacement increases by 3.67–13.90%, and late rejected
  replacement by 0.24–0.78%. No-op expiry is unchanged. All 192 repeated pairs
  match in total and exclusive per-function Ir/Dr/Dw. The complete operation
  includes host materialization, provider work, copying, publication or abort
  and release. These are software counts using the public conformance provider,
  not latency or private-backend performance. The report SHA-256 is
  `6cbf70ec11f1d89c87185c5e11ffec856796e8a3459507baa694426f9c9ab75e`.
- Python performance review for 0.18.0 was accepted by David on 2026-10-01. The post-window
  [run 36896136426](https://github.com/maelys-dev/maelys-datalog/actions/runs/36896136426)
  measured `4b997c4658764d25e75bc9dc758c03162cba9bf8`; its report SHA-256 is
  `eafe3b679393a675e0426d8c74ecbbdeddce1cad97fcd2b3f8dc44a79ab2c037`.
  The positive control passes; 31 rows against v0.17.0 and nine against the
  anchor require review, including seven and two complete-request statistics,
  respectively. Recurring complete-request alerts against v0.17.0 include
  LARGE/Release 93-integer convenience median (+2.59/+2.64%) and p95
  (+2.25/+3.12%), and SMALL/Release seven-symbol convenience p95
  (+78.33/+2.61%). The isolated SMALL/Release 93-integer prepared p95
  (+61.76% in round one) is retained. These observations are unattributed.
  The post-header [run 36906281900](https://github.com/maelys-dev/maelys-datalog/actions/runs/36906281900)
  measured `a279e6a30b186b1bc9071a225dc15e341d59a51d`; its report SHA-256 is
  `bc7965e2d7ef553895153a986b55afecc77a504e80ac999549315a16f8bf7ec6`.
  Its positive control also passes. It retains 24 review rows against v0.17.0
  and eleven against the anchor. Four complete-request rows require review,
  each in one round only, including SMALL/default seven-integer convenience
  p95 (+29.47/+0.39%). No complete-request row exceeds the null envelope in
  both rounds of this run. Recurring input/query phase p95 alerts on
  SMALL/Release seven-symbol prepared sessions reach +53.96/+16.19% and
  +54.30/+29.92%; separately sampled phase loops do not attribute total latency.
  Neither run replaces the other. All 6,754,272 CSV samples and 22,848 raw
  process records across both reports were independently checked, reproducing
  every comparison, control and classification. Details and the decision
  are in `docs/validation/v0.18-release-review.md`.
- On 2026-10-01, David explicitly accepted both concrete Python reports,
  runs 36896136426 and 36906281900, for 0.18.0 and authorized the cut and
  publication after the checks and release gate. David reports identical
  ordinary native instruction counts between v0.17.0 and `a279e6a`; the
  Python `engine.py` implementation is unchanged. For this release decision,
  the alerts are treated as unattributed measurement variability. Their raw
  `review_required` classifications and all observations remain unchanged;
  equal software work does not establish equal cycles or identify a mechanism.
  No performance claim is made for the precompiled wheels. Later changes in
  this release preparation are documentation/version only.

## 0.17.0 — 2026-10-01

### Added

- Expose retained session input transactions in Python and the common
  JavaScript/TypeScript binding (native Node and WASM): explicit uint64 bases,
  bounded add/remove batches, complete replacement, frozen vocabulary and the
  existing result/explanation lifetimes. Both batches are staged before native
  publication; stale bases and failed operations preserve committed input.
  Bindings own attachment storage; conversions still allocate. No public C or
  backend ABI change, allocator service or incremental solver is introduced.
  See `docs/binding-input-transactions.md`.

### Validation and performance review

- [PR #156](https://github.com/maelys-dev/maelys-datalog/pull/156) qualifies
  signed runtime/binding commit `a1f0c8efb1b4f40cc677ed853919d25bc51a82a7`:
  31 CI checks, installed SMALL/LARGE SDKs, native/WASM/Python parity,
  allocation guards, sanitizers, generated transactions and binding mutations.
  The four receipt-bound candidate archives were assembled into an npm package,
  installed and consumed, including CJS/ESM, TypeScript, browser and worker paths.
- The complete [Python run 36858838002](https://github.com/maelys-dev/maelys-datalog/actions/runs/36858838002)
  measured that commit against v0.16.0 and the v0.11.1 anchor. Its schema-4
  `report.json` SHA-256 is
  `8438cc96757a8dd24dac27cef02a0882b7dbdee4fa58829cf548d9dca8241d4e`.
  The positive control is detected in every configuration and both rounds;
  all 3,377,136 samples and the matched null controls are retained. The report
  remains `review_required`: 42 statistic rows versus v0.16.0 and nine versus
  the anchor. Four complete-request rows exceed their matched null envelope,
  each in one round only (LARGE/Release prepared seven-symbol median/p95 and
  prepared 93-integer median/p95). Three phase rows recur in both rounds:
  LARGE/Release 93-symbol convenience close (+7.96%/+7.25%), SMALL/default
  seven-integer convenience close (+5.23%/+7.36%), and SMALL/default
  93-integer convenience solve (+1.75%/+1.25%). Informative cold observations
  and every other phase alert remain in the original report.
- On 2026-10-01, David accepted this concrete Python report for 0.17.0 and
  authorized merging #156 and publishing after the checks and release gate.
  The native engine is unchanged. David reports that an isolated binding
  measurement against the same native library attributes the recurring close
  and solve alerts to the added lifetime checks, at 50–90 ns per request.
  This separately reported measurement is not a conversion of the complete
  lifecycle phase timings and does not erase or reclassify their observations.
  No speedup for the new transaction API is claimed. Subsequent changelog and
  version-only changes do not alter the measured runtime, binding or harness.

## 0.16.0 — 2026-10-01

Consumer API 2 and program ABI 2 remain unchanged. Backend ABI 7 is negotiated
separately; ABI 5/6 retain their existing snapshot and resource contracts.
Retained inputs and backend transaction delivery are explicit opt-ins. The
reference solver may still recompute the complete IDB; this release does not
add a private incremental algorithm or elastic allocation.
On 2026-10-01, David accepted the documented Python latency tradeoff in runs
36716930598 and 36748769040 and authorized 0.16.0 publication after the checks
and release gate. This includes the five recurring SMALL/default median and
p95 observations of +1.1% to +5.0%. The scoped ordinary native path's +0.003%
instruction difference informed that decision; it does not establish a cause
for the timing differences. Code layout remains a hypothesis, and the latency
observations remain unattributed. The reports, hashes and explicit decision
are preserved in changelog PR #154; their review classifications are unchanged.

### Added

- Extend loaded-library limit queries with policy atom count and byte bounds.
  Add allocation-free scalar queries for a selected policy's compiled predicate,
  fact and normalized rule counts, with Python and common JavaScript/TypeScript
  accessors. Build ceilings, program counts and effective session quotas remain
  separate. No solver, fingerprint or backend ABI change.
- Add explicit fixed-vocabulary retained session inputs in
  `maelys/datalog_transactions.h`: caller-owned storage, independently bounded
  raw add/remove batches, add-wins linear composition, snapshot replacement,
  incarnation/generation validation and atomic publication. ABI 5/6 providers
  continue receiving complete snapshots. Existing window adapters use each
  bank's replacement entry; result/explanation leases still govern publication.
  Ordinary sessions keep their behavior and identity; the opt-in contract has
  a distinct execution fingerprint. No incremental derivation algorithm or
  growing input dictionary is introduced.
- Add an explicitly selected, separately typed ABI 7 input-transaction provider
  descriptor. Providers receive replacement or add/remove views, with base and
  next-generation tokens, instead of a compulsory public snapshot conversion.
  Complete IDB emission and commit/abort/explanation leases are unchanged;
  ABI 5/6 providers retain snapshot delivery. Native canonical EDB materialization
  still occurs. A public projection-only conformance fixture exercises the
  protocol; no private incremental solver or language capability is added.

### Validation and performance review

- The three feature PRs (#151, #152 and #153) each passed 31 checks on their
  final heads. Merged main `6be1e1e46854487fc502a8982c83eab834baf752`
  has the same complete tree as qualified `23e7c2e1ba9b87dc26063c95ecdd40b38ff2a7d5`.
  Validation includes installed C consumers, SMALL/LARGE, allocation guards,
  sanitizers, seeded differential transactions, separately compiled ABI 5/6/7
  providers, window commit/abort paths and rebuilt negative controls.
- The scoped hosted instruction experiments retain both improvements and
  regressions: small supplied deltas can avoid host conversion work, while
  large add/remove batches and the conformance provider's linear searches can
  cost more than snapshot delivery. Full native EDB materialization and complete
  IDB output remain in the accounting. Software instruction counts do not
  establish latency or whole-request O(delta) behavior.
- The original [Python run 36716930598](https://github.com/maelys-dev/maelys-datalog/actions/runs/36716930598)
  on `88718e3a8fccd968c50df05e099f133b2635ad2a` remains `review_required`:
  55 statistic rows require review, including ten complete-request rows
  against v0.15.0, three beyond the matching null envelope in both rounds.
  Retain the isolated SMALL/Release seven-symbol convenience p95 of +16.26%
  in round two. The later test-brace fix and squash merges do not change the
  measured runtime, bindings, build or benchmark code.
- The automatic [main Python run 36748769040](https://github.com/maelys-dev/maelys-datalog/actions/runs/36748769040)
  on `6be1e1e46854487fc502a8982c83eab834baf752` also remains
  `review_required`: 73 statistic rows require review, including eighteen
  complete-request rows against v0.15.0. Five exceed the matching null envelope
  in both rounds: SMALL/default prepared seven-integer p95 (+4.95%/+3.68%),
  prepared 93-symbol median (+2.02%/+1.57%) and p95 (+3.23%/+1.49%), and
  convenience 93-symbol median (+1.39%/+1.07%) and p95 (+2.08%/+1.72%).
  Both reports have valid positive controls; all raw classifications and
  informative cold observations are retained. The second report does not
  replace the first. These latency observations remain unattributed; nearly
  equal native instruction counts do not exclude a latency effect or identify
  a placement, process or allocator mechanism.

## 0.15.0 — 2026-09-30

The common JavaScript/TypeScript binding replaces the retired WASM package.
The optional backend allocator and input-delta API remain separate proposals.
Consumer API 2, program ABI 2 and backend ABI 5/6 are unchanged.
Python performance review and release approval are recorded in the changelog
pull request before the release cut.

### Added

- Add one JavaScript/TypeScript consumer API with native Node-API and WASM
  implementations, independent resource ownership, manifests, fixed capacities,
  typed results, diagnostics and canonical explanations. Package both profiles
  as `@maelys-dev/datalog`. This release retires `@maelys-dev/datalog-wasm`,
  `MaelysPlayground`, the old C bridge, build scripts and legacy archive/channel
  immediately; pinned historical releases remain available. See the
  [migration contract](bindings/javascript/README.md#sdk-compatibility-and-migration).
- Add `maelys_datalog_policy_load_manifest_buffer` with the same manifest
  contract as the stable file loader; preserve Advanced memory loading semantics.
- Pin native JavaScript compatibility to glibc >= 2.34 or macOS arm64 >= 13.5,
  with stripped addons exporting only Node-API registration. Release packaging
  uses a checksummed Node distribution and rejects binary compatibility drift.
  Python parity constructs its own clean SDK; Node CI includes 22, 24 and 26.

### Changed

- Adopt maelys-release v0.62.2 through its generator, pinning commit
  `5148671abf3a1b437025881d10fd768efb9de5b3` for CI, release and registry channel
  workflows. Artifact construction and the product runtime are unchanged by
  this adoption.

## 0.14.0 — 2026-09-29

Performance tradeoff accepted by David on 2026-09-29; publication follows the
normal release checks.
Consumer API 2 and program ABI 2 remain unchanged. Backend ABI 6 is additive;
ABI 5 remains available under its existing default resource contract.

### Added

- Fixed session capacities E/D/S/T and a separate backend ABI 6 resource
  contract. E/D payload reservations are sized; S/T are exact admission limits,
  but lowering S/T does not yet reduce the profile-sized dictionary reservation.
  Quotas are normalized separately from program/build bounds and passed to both
  ABI 6 sizing and preparation. Unsupported nondefault ABI 5 combinations and
  reserved elastic/allocator modes are refused explicitly. Default behavior
  and execution identity are preserved.

### Changed

- Native session constructors consolidate their host regions into one aligned
  allocation and can reuse one bounded equal-sized idle block after close.
  Caller-owned storage and active result leases are excluded. Retained memory
  is additional to live-session reservations and is released at native library
  teardown; no malloc tuning or public API is added. Reuse is conditional on
  size and availability; Python/CFFI still allocate. See the
  ownership and qualification limits.

- Disposable `solve_once` workspaces use `malloc` plus metadata initialization
  instead of zeroing the complete reservation with `calloc`. Used facts, proof
  indices and provenance validity are initialized before reading; unused payload
  is not exposed. This removes a fixed initialization cost from the allocating
  microbenchmark, not from an already prepared session. See the scoped local
  and hosted timing evidence and qualification limits in
  session resources validation.

### Performance review and accepted limits

- Merged main `9260b2ded45cc0a4595c4ad1a444b638f46005ed` passes all 17 CI checks.
  The complete default-glibc [Python run 36610272911](https://github.com/maelys-dev/maelys-datalog/actions/runs/36610272911)
  has valid positive controls in all 32 case/configuration pairs, but remains
  `review_required`. Compared with v0.13.0, SMALL/default prepared requests
  retain three complete-request alerts beyond the matching null envelope:
  seven-symbol medians +1.78% / +2.18% in the two rounds, and 93-integer median
  +2.06% and p95 +2.56% in round two (round one indeterminate). These observations
  are not attributed to an engine mechanism. The report also retains 39 warm
  phase triggers and informative cold findings.
- In that same run, convenience-request medians are lower beyond their A/A
  floors in both rounds by 10.45–16.02% for SMALL/7 facts, 57.73–62.96% for
  LARGE/7 and 15.20–21.49% for LARGE/93. These comparisons include multiple
  changes and do not attribute the whole improvement to recycling. They do
  not cancel the prepared-session observations.
- The named release review records
  immutable revisions, report SHA-256, raw verification, controls, all remaining
  findings and attribution limits. Earlier reports, including 93-integer
  prepared +1.84–4.29% and the isolated seven-symbol +21.75% median event,
  remain preserved in session recycling validation.
  David explicitly accepted this named report's documented tradeoff for 0.14.0
  publication on 2026-09-29, including these unresolved observations. The
  decision is separate from earlier merge-only approvals and does not claim
  absence of regressions or an explanation of the remaining latency events.

## 0.13.0 — 2026-09-27

Transactional window context and explicit expiration. Consumer API 2, program
ABI 2 and backend ABI 5 are unchanged; the retired header path is an intentional
source migration.

### Changed

- Both window adapters are declared in `<maelys/datalog_window.h>`.
  `<maelys/datalog_group_window.h>` is removed from the source and installed SDK,
  without a forwarding header. Replace that include and rebuild consumers
  against a clean SDK prefix; an in-place installation can leave obsolete files.
  Existing handles, signatures and public record layouts are retained.

### Added

- Configured window storage/init functions accept a bounded static-fact capacity
  in `maelys_datalog_window_options_t`. `replace_static` replaces the complete
  mutable static EDB and recomputes it with retained events immediately, without
  inserting an event or consuming an occurrence/group ID. NULL/0 clears it.
  Static input survives FIFO eviction and participates in normal set semantics;
  group facts survive while any retained group or static input supplies them.
- Opt-in expiration storage supports `push_until` with an absolute caller-defined
  uint64 deadline and `expire(now)` without insertion. Expiry removes every timed
  event/group whose deadline is <= now, retains survivor order and static input,
  and consumes no ID. The watermark advances only on success and cannot move
  backwards; new deadlines at/before it are rejected. Ordinary pushes remain
  untimed. No clock is read and no insertion implicitly advances time.
- An expiry with nothing due updates only the watermark: no solve, backend call
  or result invalidation occurs. Other mutations publish only after candidate
  solving and release of the old result lease. Failures preserve committed facts,
  text, result, cursor and watermark, including live explanation leases, backend
  errors and derivation/aggregate failures after removal through negation.
- Caller-owned storage queries include both candidate/committed banks and all
  adapter scratch. Static and event slots have separate raw bounds and share a
  per-bank text budget; no runtime allocation, growth or heap fallback is added.
  Deadline arrays are reserved only when enabled. Their payload on the checked
  64-bit layout is 32 bytes per event/group slot across both banks, plus queried
  alignment padding. Sessions, results and explanation storage remain additional.
- A session-capacity design and reproducible native storage inventory document
  the current 286,040/476,504-byte reference reservation and explicitly separate
  arithmetic payload projections from implemented storage requirements. No sized
  session API is introduced. Program/build limits exposed through `program_info`
  remain distinct from proposed per-session quotas.

### Validation

- Both adapters are checked against independent snapshots for static replacement,
  revocation without insertion, canonical IDs, duplicates, normalization, FIFO
  retention and rejection. Expiry checks cover unordered/equal/maximal deadlines,
  mixed untimed events, empty and multi-fact groups, survivor slices, exhausted
  IDs, no-op result stability and rollback after negation-induced overflow.
- Allocation guards include input and deadline banks in byte-exact rollback
  comparisons and exercise success/reuse with engine allocators disabled.
  Installed static/shared SDK consumers check exact canonical inputs and the
  backend ABI 5 commit/abort boundary. SMALL/LARGE, memory scribbling and
  ASan/UBSan checks pass. These are functional and allocation guarantees, not
  a claim of faster solving or whole-application zero allocation.

### Python performance and measurement limits

- The [integrated candidate report](https://github.com/maelys-dev/maelys-datalog/actions/runs/36331650860)
  on `21ca681` validates the injected three-request control in both rounds of all
  32 case/configuration pairs. It remains `review_required`, not a general
  absence of regressions. Against v0.12.0, SMALL-default / 7-integer-prepared
  complete-request median is +2.14% / +0.68% (A/A floor 0.58%), and LARGE-default /
  7-symbol-prepared cold median is +2.80% / +6.28% (floor 1.82%). Both classify
  slower in both rounds. The warm medians are 82.874/83.045 microseconds versus
  81.141/82.484; the cold medians are 249.375/248.313 versus 242.592/233.645.
- Against the durable v0.11.1 anchor, 27 of 32 warm complete-request medians
  classify faster in both rounds, but LARGE-Release / 7-symbol-prepared cold
  p95 is +22.29% / +6.67% (floor 4.55%). Single-round alerts remain visible,
  including LARGE-Release / 93-integer-prepared complete-request p95 at
  +26.00% / +1.14% against v0.12.0 (floor 4.56%; slower/indeterminate).
- The artifact retains every phase observation and separate observer/storage
  control. These controls also show timing perturbations; they do not correct
  the candidate measurements or explain their cause. Separate phase and total
  loops cannot be paired by sample index. A/A floors describe within-binary
  repeatability, not all placement or runner effects. No engine, binding or
  runner cause is established by these timings; the concrete release decision
  is recorded in the changelog pull request.

## 0.12.0 — 2026-09-27

Session storage reductions and Python consumer performance review. Consumer
API 2 and backend ABI 5 are unchanged.

### Changed

- Reserve canonical input export storage only for sessions whose backend solve
  callback consumes exported facts. The reference borrows materialized inputs
  directly and no longer reserves the unused export array. External backends
  retain their canonical input contract and creation-time reservation; no
  additional allocation or public API/backend ABI change.
- Reference results expose a read-only view of the finalized native derived
  facts, eliminating the public result's duplicate array and its export/import
  conversions. External backends keep runtime-owned emission storage reserved
  at session creation. Canonical enumeration and result/explanation leases are
  preserved.
- Prepared native results borrow session-owned materialized inputs under the
  same result/explanation lease. Legacy direct solves and copying workspaces
  retain independent EDB snapshots. Caller input buffers may still be cleared
  after solve. No allocation is deferred to solve or explanation preparation.
- Normal transaction resets copy only live policy symbol text and entries plus
  the full hash index, avoiding the unused dictionary capacity. Rejections keep
  the full byte-for-byte dictionary restoration. Session reservation is unchanged
  by this reset optimization.
- On the checked 64-bit SMALL/LARGE builds, a reference session sharing an
  engine-owned policy reserves 286,040/476,504 bytes instead of 515,416/935,256,
  saving 224/448 KiB across the same three engine allocations. Policy creation
  and optional workspaces are excluded. This is a reservation reduction, not
  a claim of faster solving or lower Python process RSS.

### Validation

- Python lifecycle performance now has deterministic call budgets in SDK CI and
  an automatic main-commit benchmark against the previous release and v0.11.1,
  with v0.11.0 retained as an informative historical comparison. A benchmark-only
  positive control executes three complete requests using the same v0.11.1
  binary; detection is required in both rounds of every case/configuration.
  This validates detection of that coarse cost, not arbitrary smaller slowdowns.
  Before cutting a release,
  maintainers review the report and record their decision in the changelog PR.
  Timing observations remain visible without an automatic timing gate at the
  tag; they are not automatically attributed to the engine. See
  `docs/python-performance.md`.
- Schema-3 Python measurements record contemporaneous wall/thread CPU clocks,
  CPU IDs, resource counters and GC intervals, with fixed sample storage and
  adjacent calibration probes. Separate observer/storage controls retain their
  perturbation. Original uninstrumented reports remain unchanged; the two
  protocols' absolute latencies are not interchangeable.

### Performance and measurement limits

- The [hosted Python measurement](https://github.com/maelys-dev/maelys-datalog/actions/runs/36308020794)
  on integrated commit `f975be6` detected the injected control in both rounds of
  all 32 case/configuration pairs. Against v0.11.1, 30 of 32 warm complete-request
  medians and all eight cold medians classify faster in both rounds; the other
  warm medians retain indeterminate rounds. This validates detection of the
  injected three-request cost, not sensitivity to every smaller regression.
- The report remains `review_required`: SMALL-Release / 7-integer-prepared
  complete-request p95 is 221.984 versus 89.587 microseconds in one round
  (+147.79%, A/A floor 4.63%), and 90.980 versus 88.955 in the other (+2.28%,
  indeterminate). The earlier run also retained a single-round p95 alert for
  this case. No complete-request metric is slower in both rounds of the new
  run, but the recurring tail observation remains unresolved. Phase diagnostics
  additionally retain SMALL-Release / 93-symbol-prepared query p95
  (+10.92% / +10.27%) and SMALL-default / 7-symbol-prepared input median
  (+0.89% / +0.82%) above their own floors in both rounds. Timings do not
  establish an engine, allocator or runner cause, or a general latency guarantee.
- The [bounded instruction diagnostic](https://github.com/maelys-dev/maelys-datalog/actions/runs/36313532322)
  reuses the original SDK binaries and checks 16 declared transaction positions
  in 7/93-integer-prepared requests. All 128 profiles and repeated per-function
  counts validate; complete-request Callgrind Ir decreases by 7.67--7.94%, and
  native function counts stay constant across the positions within each case
  and revision. These separate software counts neither measure hardware cycles
  nor establish the cause of the original transient latency event.
- The [instrumented full matrix](https://github.com/maelys-dev/maelys-datalog/actions/runs/36316284376)
  on `b0c312b`, with unchanged runtime/binding code, validates the injected control
  in all 32 case/configuration pairs and retains 814,464 request observations.
  No warm total median or p95 exceeds its A/A floor in that run. It still reports
  `review_required`: SMALL-default / 7-symbol-solve cold p95 is -1.48% / +4.65%
  (floor 1.55%); phase alerts include LARGE-Release / 7-symbol-solve query p95
  +2.92% / +3.92% (floor 1.46%). This does not reclassify earlier reports.
- The maintainer accepted these documented uncertainties for 0.12.0 after
  reviewing the reservation gains, functional checks and bounded diagnostics.
  The original +147.79% event remains unattributed; publication is not a claim
  of universally unchanged or improved Python latency. Self-hosted ARM64
  measurements remain a separate follow-up when a runner is available.

## 0.11.1 — 2026-09-26

### Changed

- Sessions share engine-owned immutable compiled policies and keep a separate
  transaction dictionary, eliminating full ruleset copies on that path.
  Caller-owned policy storage still receives an independent session snapshot.
  Closing a policy releases its handle; shared storage survives until the last
  session closes. No session cache, public API or backend ABI change.
- Session destruction no longer clears storage immediately before freeing it.
  Reserved public/native results initialize metadata only, using the same payload
  validity rules for their first solve and subsequent reuse.
  Default Python preparation uses the public session constructor without an
  intermediate configuration handle. Explicit configuration remains supported.
- Native result arrays retain their pre-change offsets; the transaction
  dictionary pointer is stored after the payload and assigned before each solve.

### Performance and measurement limits

- A reference SMALL session sharing an engine-owned policy reserves 515,416
  bytes instead of 1,178,352 (56.3% less), across the same three engine
  allocations. This excludes the already-created policy and optional
  explanation/backend storage; Python/CFFI still allocate their own objects.
- On the original candidate before the final result-field relocation, a local
  SMALL quickstart with Python 3.14.7 on macOS arm64 measured a total median of
  39.708 instead of 68.958 microseconds versus 0.11.0 (42.4% less). It remained
  2.03% above the 0.9.1 reference, above that reference's 0.43% A/A floor.
  Local Linux arm64 Callgrind counts for SMALL/7 session creation fell from
  176,058 to 28,370 software instructions. These setup measurements were not
  repeated after the field relocation and are not general latency guarantees.
- For the final engine layout, eight declared prepared-session fixtures on
  hosted x86-64 retain an increase of 0.217% to 0.722% in scoped Callgrind Ir
  versus 0.11.0. Per-function Ir/Dr/Dw repeat across processes and the two text
  placements; materialization and string comparisons contribute to the extra
  work. These are software counts, not hardware cycles or a bound for every
  program. The [three-revision run](https://github.com/maelys-dev/maelys-datalog/actions/runs/36265486587)
  retains the measurements and checked outputs.
- The same run's complete session matrix retains 336 slower, 30 faster and
  256 indeterminate metrics for revised/base; revised/original retains
  146/27/449 respectively. Restoring the offsets did not remove the observed
  regressions. Their attribution remains unresolved by this protocol: A/A
  floors describe one binary's repeatability, and equal instruction counts on
  the eight diagnostic fixtures establish neither equal cycle costs nor
  equivalence of the full matrix. The setup and memory gains are an explicit
  tradeoff with the quantified instruction cost and unresolved latency effects,
  not a claim of regression-free prepared sessions. The
  [earlier hosted run](https://github.com/maelys-dev/maelys-datalog/actions/runs/36257327159)
  remains separate evidence from a different host.

## 0.11.0 — 2026-09-25

Backend preparation storage and publication acceptance
([#115](https://github.com/maelys-dev/maelys-datalog/pull/115)).

### Breaking

- Backend ABI 5 adds `storage_requirements`, changes preparation to
  `prepare(program, storage, out_state)`, and requires an infallible `commit`.
  ABI 4 descriptors and mismatched descriptor sizes are rejected before any
  callback. Custom backends must be recompiled and migrated.
- Caller-owned backend storage is configured through the opaque session config;
  the host validates size/alignment and never accesses or frees its contents.
  A successful solve remains a candidate until host acceptance; built-in windows
  commit only at publication, and discard unpublished candidates without commit.
  Consumer API 2, program ABI 2 and diagnostic ABI 1 (1328 bytes) are unchanged.
  See the 0.11.0 migration addendum.

## 0.10.0 — 2026-09-24

Coordinated C, Python, Wasm and SDK migration. The released contracts are
consumer API 2, frontend/program ABI 2 and backend ABI 4. Recompile C/CFFI
consumers and migrate removed interfaces; there are no compatibility aliases.

- C declarations, input types and callback/diagnostic contracts change together
  in [#98](https://github.com/maelys-dev/maelys-datalog/pull/98),
  [#102](https://github.com/maelys-dev/maelys-datalog/pull/102) and
  [#103](https://github.com/maelys-dev/maelys-datalog/pull/103).
- Python [#106](https://github.com/maelys-dev/maelys-datalog/pull/106),
  Wasm [#107](https://github.com/maelys-dev/maelys-datalog/pull/107) and native
  archives [#108](https://github.com/maelys-dev/maelys-datalog/pull/108) move
  together to the installed public SDK.
- This release also includes domain initializers
  [#101](https://github.com/maelys-dev/maelys-datalog/pull/101), solver changes
  [#104](https://github.com/maelys-dev/maelys-datalog/pull/104) and
  [#105](https://github.com/maelys-dev/maelys-datalog/pull/105), reproducible
  archives [#109](https://github.com/maelys-dev/maelys-datalog/pull/109), and
  aggregate diagnostics [#110](https://github.com/maelys-dev/maelys-datalog/pull/110)
  with defensive initialization [#111](https://github.com/maelys-dev/maelys-datalog/pull/111).

### Added

- Aggregate rejections now distinguish `solve_aggregate_domain_error` from
  `solve_sum_overflow`, preserving `INVALID_FIELD` and atomic failure. The
  diagnostic names the source predicate, operator, projected argument, offending
  typed value (or first overflowing partial sum) and numeric bound. A new
  `DIAGNOSTIC_AGGREGATE` presence bit uses existing fields; public layouts and
  backend ABI 4 are unchanged. Update exhaustive diagnostic-code switches for
  the two additive codes. Python carries the common fields; Wasm exposes an
  immutable `aggregate` section with exact decimal integer text.

- Advanced operations on the existing application handles: in-memory manifest
  bundles, caller-owned policy storage, bounded domain installers, composed
  session backend/context configuration, reference structured explanations,
  filter statistics and the decision-precedence helper. Caller-owned policy
  storage does not imply a heap-free loader or session constructor.

- `MAELYS_DATALOG_DOMAIN_NO_ATOMS` and `MAELYS_DATALOG_DOMAIN_WITH_ATOMS`
  initialize public domain declarations in C and C++, deriving counts from
  fixed-size arrays. Registration remains explicit; no allocation, exported
  symbol, layout or backend ABI change. An empty policy-source vocabulary does
  not restrict request EDB symbols or change loading permissions.

### Changed

- Initialize aggregate rejection scratch before evaluation, including on the
  successful path. Current rejection sites already populate it; this defensive
  change protects against a future propagated error that omits those fields.
  Aggregate evaluation remains outside the ordinary rule-derivation frame.
  Public layouts, diagnostic codes, statuses and backend ABI 4 are unchanged.

- Native release builds retain debug information with canonical source/build
  paths. Tar/gzip metadata is normalized to `SOURCE_DATE_EPOCH` (default: source
  commit time). Two independent builds under different paths are checked on
  SMALL/LARGE. Reproduction requires the same toolchain, flags and inputs;
  receipts/provenance remain records of each execution.

- Native SDK archives now use the CMake installation inventory. Ship the complete
  public `maelys/` surface, including `datalog_details.h` required by the facade
  and `datalog_advanced.h`, plus the installed conformance kit and MIT starters.
  Stop distributing `maelys_datalog.h`, the historical version-macro header,
  `src/` and `common/` implementation headers; migrate consumers to the public
  facade or advanced/extension headers and recompile for 0.10.0. Native release
  archives remain SMALL/static; CMake still supports SMALL/LARGE and shared
  libraries. Extracted-archive consumers and deliberate missing/private-header
  mutations now guard packaging on both profiles. No engine/API/ABI change.

- Replace the Wasm native-object binding with an installed-public-SDK consumer.
  A single typed API accepts atomic multi-predicate batches and arities 0–4,
  transports signed int64 exactly (`bigint`, or safe integer `number` inputs),
  and returns all integers as `bigint`. Add explicit source atoms, Why-false,
  immutable structured diagnostics, three fingerprints and explicit `close`.
  Remove input symbol IDs, raw engine exports and historical core/examples JS
  targets without aliases. Types are supplied by the SDK and mandatory in the
  release package. Unknown-symbol explanations now throw NOT_FOUND; absent
  Why-true returns canonical not-derived text. See [the v0.10.0 binding guide](https://github.com/maelys-dev/maelys-datalog/blob/v0.10.0/bindings/wasm/README.md)
  for the full migration and allocation/lifetime contracts. Native engine API,
  backend ABI, algorithms and layouts are unchanged by this adapter migration.


- Consolidate Python on one `maelys_datalog` package, using the former
  `python-next` implementation directly against the installed public SDK.
  Remove `maelys_datalog_next`, the native-object C shim, its CMake option/target,
  and ruleset-scoped raw symbol inputs without compatibility aliases. Sessions,
  atomic bounded inputs, result-owned term views, diagnostics and both explanation
  kinds are available through the single package. `Status` names native errors.
  Predicate flags, explanation absence, thread confinement and explicit cleanup
  require caller migration; see `bindings/python/README.md`. Python/CFFI still
  allocate. SMALL/LARGE tests compile outside the checkout against a fresh SDK;
  independent expected answers and migrated V1 contracts replace dual-binding
  parity. Native archives now share CMake's public installation inventory.


- Reference solving classifies base-predicate presence once per rule application
  and skips base fact membership for derived heads whose predicate is absent.
  Low-level hand-built bases retain duplicate suppression before capacity errors,
  with binary membership in the sorted EDB. IDB duplicate handling, storage
  bounds, existing field offsets and public/backend contracts are unchanged.

- Reused sessions reset live metadata and the required pointer/index scratch
  instead of clearing their whole fact and symbol-pointer capacity on every
  successful materialization. Each inserted fact is fully initialized before
  publication; rejected transactions retain complete cleanup. Storage bounds,
  canonical results, allocation guarantees and ABI layouts are unchanged.

- **0.10.0 migration:** the common diagnostic has an explicit size/version
  initialization protocol, separate status and precise code, independent detail
  sections and owned bounded text. Consumer API 2, frontend/program ABI 2 and
  backend ABI 4 reject older callback contracts before invocation. The private
  solver diagnostic remains compact. This ABI 4 does not introduce deltas or
  freeze the future resource contract; subsequent incompatible changes need a
  different version. Recompile C/CFFI consumers; no compatibility alias remains.

- Share application declarations as `maelys_datalog_value_t`, `fact_t`,
  `predicate_t`, `domain_t`, `term_view_t` and `fact_view_t` (all with the
  `maelys_datalog_` prefix), without compatibility aliases. Rename native solver
  representations to `maelys_datalog_internal_*_t`. Prepared materialization
  consumes the common input facts directly; full-batch shape validation, typed
  identity, boolean normalization and bounded allocation-free execution remain.
- Use `maelys_datalog_limit_get` as the single C build-capacity accessor. Remove
  `maelys_datalog_build_limits_t` and `maelys_datalog_get_build_limits`; Python and
  Wasm read the scalar limits while preserving their existing language-level
  results. Rebuild C/CFFI consumers for the coordinated 0.10.0 source migration.
  These type-name changes alone preserve existing layouts and callback signatures;
  the coordinated diagnostic migration above requires backend ABI 4. They do not
  implement the future resource contract.

- Unify predicate declarations on `maelys_datalog_predicate_t` for stable
  and low-level domains and inline domain loading. Remove
  `maelys_datalog_predicate_def_t` and `maelys_py_predicate_def_t` without aliases;
  migrate declarations from `kind_flags` to `flags` and rebuild low-level/CFFI
  consumers together. The declaration migration changes the advanced interfaces
  while preserving stable C declaration layouts; the diagnostic migration above
  separately changes backend and program callback contracts.
- Separate declarations from private owned registry entries, retaining inline
  bounded names and existing registry/ruleset layouts. Registration copies input
  strings synchronously without allocation. The legacy Python shim and its
  redundant process-wide domain table are removed. Language bindings now use the
  public SDK as described above.

## 0.9.1 — 2026-09-23

One fix on the low-level domain registry. No public surface, behavior,
identity or ABI change for declarative consumers.

### Fixed

- Low-level domains now install their declared `atoms` after a successful
  `install_predicates` callback, as table-based domains already do. Callback
  failures stop installation; atom installation errors are propagated. Previously
  the callback path returned early and silently ignored the atom table. Stable
  consumer types and backend ABI 3 layouts are unchanged.

## 0.9.0 — 2026-09-23

Multi-fact event windows: one group may contribute several facts, shared
facts survive until their last contributing group expires. Consumer API v1,
backend ABI 3 and program ABI 1 layouts remain unchanged.

### Added

- Native multi-fact event windows in `<maelys/datalog_group_window.h>`, with
  caller-owned fixed storage and separate group, raw contribution, unique-fact
  and text capacities. Group IDs stay outside facts; shared facts survive until
  their last contributing group expires. Empty groups advance retention normally.
  Boolean normalization and typed union preserve existing Datalog semantics.
  The raw contribution capacity is capped at `MAX_EDB_FACTS` (1,024 in SMALL,
  2,048 in LARGE); every retained duplicate consumes a contribution slot,
  even when the union contains very few unique facts.
- Atomic publication of the retained groups, union, result and cursor using two
  borrowed sessions. Rejection preserves committed bytes and views; closed
  handles reject before accessing returned sessions. Allocation guards, generated
  independent FIFO/set oracles and installed static/shared consumers cover both
  SMALL and LARGE. Existing single-fact windows and backend ABI 3
  remain unchanged.

## 0.8.0 — 2026-09-23

A bounded last-N event window over the public facade, and the read-only
accessors it needed. Consumer API v1, backend ABI 3 and program ABI 1
layouts remain unchanged.

### Added

- Native last-N event windows in `<maelys/datalog_window.h>`: caller-owned bounded
  storage, two borrowed sessions, generated integer occurrence IDs, complete
  snapshot recomputation and atomic expiry/insertion/result publication. Rejection
  preserves the previous result and cursor. The adapter allocates nothing;
  session creation and existing explanation/provider exceptions remain separate.
  Closing clears borrowed references and rejects further operations while the
  caller arena remains alive and unmodified, including after sessions are freed.
- Constant-time `input_edb_text_usage` and `window_text_usage` report interned
  predicate/symbol bytes including NULs and their configured text capacity.
  Window usage describes the committed input bank, remains unchanged on failure,
  and can decrease after expiry; candidate/session memory is not included.
- Read-only `input_edb_view` for ordered raw entries. The window adapter consumes
  only the public facade and ships in the installed native SDK. Existing ABI
  layouts and language syntax are unchanged; Python/JS window bindings and
  incremental maintenance are not introduced.

## 0.7.1 — 2026-09-22

A named zero for the loading permissions, and a WebAssembly failure that
says which bound it met. No behavior, export, identity or ABI change.

### Added

- `MAELYS_DATALOG_PUBLIC_ALLOW_NONE` names the absence of optional manifest-loading
  permissions. Its value is permanently `0u`; existing literal-zero calls,
  behavior, exported symbols and ABI layouts are unchanged.

### Fixed

- A failed `solve` through the WebAssembly binding now reports why it stopped.
  `maelys_datalog_wasm_solve` returned the solver's status but never recorded a
  diagnostic, so every solve-time failure reached callers as a bare return code
  and a capacity ceiling could not be told from a depth ceiling or a defect. The
  message is the category name the native public API reports for the same
  failure, the hint carries the observed count and the limit where the solver
  provides them, and state rejections name the missing precondition. No public
  signature, export or identity changes.

## 0.7.0 — 2026-09-22

Three additive numeric aggregates and a read-path optimization.
Consumer API v1, backend ABI 3 and program ABI 1 layouts remain unchanged.

### Added

- Public stratified integer `min`, `max` and `sum`, with the same contextual
  syntax and variable scope as `count`. Empty extrema fail; empty sums are zero.
  Sum includes each distinct complete source fact once, preserving separate
  events of equal value. Matching non-integers and sums above 2147483647 fail
  atomically with `INVALID_FIELD`. Existing bounded storage and session leases
  remain in force; no engine allocations are added to snapshot evaluation.
- Independently negotiated `CAP_MIN`, `CAP_MAX`, `CAP_SUM` and public IR kinds
  `IR_MIN=6`, `IR_MAX=7`, `IR_SUM=8`. Python-next exposes matching capabilities.
  `CAP_AGGREGATES` remains count-only; `CAP_LANGUAGE` and ABI layouts are unchanged.
  `CAP_ALL` becomes 4095. Providers must handle or reject new enum alternatives.
- Snapshot explanations append `min`/`max`/`sum` premises, corresponding mismatch
  obstacles and `min-empty`/`max-empty` obstacles. Native premise kinds append
  6..8 and obstacle kinds 7..11; exhaustive-switch consumers need updating.
  Existing programs' identities, explanation bytes and native struct layouts
  remain unchanged. This additive language feature requires a minor release.

### Changed

- Read-only symbol lookup probes the existing hash index when the table has
  more entries than the lookup text has bytes, retaining the scan for short
  tables/long keys. Symbol identities, storage sizes and valid-table lookup
  results remain unchanged; no allocations or new index storage are introduced.

## 0.6.0 — 2026-09-21

An additive language, IR and explanation extension.
Consumer API v1, backend ABI 3 and program ABI 1 layouts remain unchanged.

### Added

- Public stratified distinct count: `count(Id, relation(...), N)` in rule bodies,
  with explicit group keys, typed projection, empty-group zero, and bounded
  allocation-free reference evaluation. A source relation may be recursive;
  recursion through an aggregate is rejected. Joins and filters use auxiliary
  relations. Ordinary predicates named `count` retain their meaning.
- Public `CAP_AGGREGATES` and `IR_COUNT`, using existing ABI 3 descriptors and
  program ABI 1 rule layouts. Backends must opt in; the historical
  `CAP_LANGUAGE` mask remains unchanged. Python-next exposes
  `Capability.AGGREGATES`. Streaming, windows and incremental updates are not
  introduced by this feature.
- Count snapshot observations in Why-true, and `count-mismatch` obstacles in
  Why-false, including prepared/caller-owned explanations. Existing programs'
  explanation bytes and identities are preserved.

### Migration

- Exhaustive public IR switches must handle or explicitly reject
  `MAELYS_DATALOG_IR_COUNT` (5). Native explanation integrations must account for
  `MAELYS_DATALOG_EXPLANATION_PREMISE_COUNT` (5) and the Why-false obstacle
  `MAELYS_DATALOG_WHY_FALSE_OBSTACLE_COUNT_MISMATCH` (6); text consumers must
  recognize the corresponding count observation and `count-mismatch` alternative.
  Existing enum numbers are unchanged. `AGGREGATES` is optional, and programs
  without aggregates emit none of these count alternatives.

### Performance

- Native session input materialization uses a bounded fact index instead of
  scanning all previously inserted facts for every duplicate check above 32
  distinct facts. Smaller sets retain the scan; fact 33 backfills the index. The index
  reuses symbol-sort scratch after interning: no session-size increase, new
  allocation, public layout or ABI change. Capacity checks still precede
  deduplication, and final sorting preserves canonical result identities.

### Tooling

- The manual revision benchmark now measures public `session_solve_edb` with
  inert and deriving policies, both profiles, integer/symbol values, input
  permutations, duplicates and strided values up to the global EDB bound.
  Full result checks and A/A noise floors precede any performance conclusion.
  Optional Callgrind and neutral-link-layout diagnostics isolate the historical
  LARGE/1024 or LARGE/2048 solve payload. Reports show the recorded CPU model and
  system in their header, including an explicit unknown value for older artifacts;
  generated evidence remains in run artifacts.

- Adopt maelys-release v0.60.0 for CI and release workflows. The three retired
  compatibility check aliases disappear; all 16 required checks retain their
  current names and branch protection is unchanged.

## 0.5.0 — 2026-09-20

### Added

- Opt-in reference-session explanation workspaces, reserved once at creation
  through `session_config_set_explanation_workspace`, or borrowed through
  `session_config_set_explanation_storage`. TRUE/FALSE share the maximum of
  their profile bounds. No default workspace, growth or allocation fallback;
  overlapping live session storage is rejected. Consumer API v1 and backend
  descriptor ABI 3 remain unchanged.
- Existing direct-text explanation calls reuse a one-entry prepared cache when
  a workspace is enabled: one exploration for measure/write/retry, no reference
  engine allocator calls after session creation. Keys use result generation,
  kind, predicate and typed values, not string addresses. Result release clears
  the internal cache; explicit prepared handles retain their existing lease.
- Python-next `ExplanationKind` and the optional `explanations=` parameter on
  `Ruleset.prepare/solve` use the session cache without changing `explain_true`
  or `explain_false`. The default stays the existing prepared path. Python/CFFI
  still allocate conversion objects, output text and Python strings; configured
  calls no longer allocate a per-call CFFI exploration workspace.

### Changed

- Explanation preparation storage exhaustion now returns the appended public
  `STORAGE_TOO_SMALL` status (-14), including configured session creation,
  `prepare_explanation` and `explain_text_in`. Existing status numbers and ABI
  layouts are unchanged, but consumers matching `PAYLOAD_TOO_LARGE` for this
  case or using exhaustive status switches must update. Text-buffer exhaustion
  still returns `PAYLOAD_TOO_LARGE`; bounded document `status=truncated` remains
  a separate successful outcome. `status_name` and callback validation recognize
  the new code. This is an observable error-contract change, not just an addition.

## 0.4.1 — 2026-09-19

Additive release: consumer API v1 and backend ABI 3 are unchanged. It adds a
one-call, allocation-free explanation path, a per-session storage bound for
the reference backend, and an aligned storage declaration.

### Added

- `maelys_datalog_result_explain_text_in` prepares, sizes, writes and releases
  an explanation in caller-owned storage, with no engine allocation on the
  reference path and no surviving handle, including after a write failure.
  Insufficient preparation storage leaves `out_required` unchanged; a short
  text buffer reports its required length excluding NUL and clears its first
  byte when capacity is nonzero. Document `status=truncated` is distinct from
  `PAYLOAD_TOO_LARGE`: increasing the text buffer does not lift search limits.
  Retrying prepares again; retained prepared handles remain the repeated-write path.
- `maelys_datalog_session_explanation_storage_bound` reports a per-kind upper
  bound including handle/alignment overhead for every reference result of the
  loaded profile. Non-reference backends return `UNSUPPORTED`; backend ABI 3
  and consumer API v1 are unchanged.
- `MAELYS_DATALOG_EXPLANATION_STORAGE(name, bytes)` declares max-aligned byte
  storage in C11/C++17 with a positive integer constant capacity, never a VLA.
  Static application budgets must be checked against the runtime session bound;
  no compile-time SDK bound or hidden allocation is provided.

## 0.4.0 — 2026-09-18

Two public contracts change in this release, both listed under Changed below:
the backend ABI moves to 3, and Why-false text now starts with the shared
`MAELYS-DATALOG-v2` envelope instead of `MAELYS-DATALOG-WHY-FALSE-v1`. The
consumer C API stays at version 1 and only grows.

### Tooling

- Python-next's 28-test suite runs after each matching legacy binding build in
  the Linux/macOS SDK jobs for SMALL and LARGE; required parity cannot skip.
- Manual-only Ubuntu revision-comparison workflow: sequential SMALL/LARGE O2
  builds, two A/A pairs before A B A B, solver and input-index probes, per-metric
  noise floors, explicit indeterminate results and raw run artifacts. This adds
  no PR check and does not change runtime behavior.

### Performance

- Input EDB string lookup uses a preallocated index and bounded undo journal.
  Rejected batches restore the complete arena, including colliding hash chains.
  The storage-requirements query includes index and journal memory separately
  from the text budget.
- Input index entries use one 16-bit disjoint-range encoding for committed
  offsets and pending ordinals, with a 16-bit before-image journal. Index/journal
  sizing is bounded by both fact and text capacities, including the one-byte
  empty string, rather than fact capacity alone. Default index/journal/generation
  storage is 58 KiB SMALL / 116 KiB LARGE, below the original 84 / 168 KiB.
- Input clear advances an 8-bit generation rather than zeroing the index;
  generation wrap alone resets its byte-per-slot generation table. Rejected
  batches preserve even stale index bytes after clear.
- A capacity-only threshold of 16 possible distinct strings selects linear
  lookup without an index/journal for tiny text budgets and indexed lookup
  otherwise. Both regimes preserve atomic append and zero allocation.

### Added

- Complete the C/C++ predicate initializer family with `EDB_QUERY`,
  `POLICY_FACT` and `POLICY_FACT_QUERY` (all prefixed `MAELYS_DATALOG_`),
  mirrored by Python-next `Predicate.edb_query()`, `policy_fact()` and
  `policy_fact_query()`. Query permission never replaces the explicit origin.
  No new native symbol, allocation, layout or ABI change.
- C11 `MAELYS_DATALOG_FACT` and `MAELYS_DATALOG_ADD_FACTS` batch conveniences:
  checked term conversions, exactly-once argument evaluation, automatic
  temporary storage and one atomic native batch call. Range diagnostics
  identify zero-based fact/term positions; no new allocation or ABI change.
- C/C++ `MAELYS_DATALOG_SYMBOL(value)` borrowed symbol initializer and C11
  `MAELYS_DATALOG_QUERY(result, present, predicate, ...)` checked query shortcut.
  The typed API remains available. Query errors leave the output unchanged;
  successful absence writes zero. No ABI change or additional allocation.
- `MAELYS_DATALOG_EDB`, `MAELYS_DATALOG_IDB` and
  `MAELYS_DATALOG_IDB_QUERY` declaration initializers in `<maelys/datalog.h>`.
  They work in C and C++, preserve the existing flags and registration checks,
  and introduce no allocation, exported symbol or ABI change.
- C11 `MAELYS_DATALOG_ADD_FACT(edb, diagnostic, predicate, ...)` convenience
  macro in `<maelys/datalog.h>`: zero to four inferred string/integer/boolean
  terms, checked signed-64-bit range, single evaluation of each argument and
  no extra allocations. `MAELYS_DATALOG_BOOL(value)` explicitly selects boolean
  semantics for C11 integer expressions such as `true` and comparisons.
  Unsupported term types fail compilation; C++ keeps the ordinary typed API.
  Public API version, ABI, exported symbols and structure layouts are unchanged.
- Python Next `Predicate.edb(name, arity)`, `Predicate.idb(name, arity)` and
  `Predicate.idb_query(name, arity)` constructors mirror the C declaration roles.
  They preserve the general constructor, public flags, immutability and existing
  domain-registration validation; no native ABI or error-contract change.
- Python Next explanation conveniences prepare native evidence once in aligned
  CFFI-owned storage, then read its size, write text and release the result lease
  even on output failure. Existing Python signatures and text formats remain
  unchanged; building requires the matching prepared-explanation facade.
- Caller-owned opaque prepared explanations: query aligned storage requirements,
  prepare Why-true/Why-false once, get the cached text size, render repeatedly,
  then release the result lease. The reference path includes Why-false scratch
  and makes no engine allocator calls; prior status, limit and payload semantics
  remain. The independent Why-false envelope migration is listed below.
- Opaque owned `maelys_datalog_input_edb_t` with atomic copied single/batch
  additions, entry count, clear/free and `maelys_datalog_session_solve_edb()`.
  The existing array solve and legacy core EDB API remain unchanged. Input
  buffers retain no borrowed strings and solve results retain no buffer pointer.
- Opaque `maelys_datalog_session_config_t` with checked setters/getters and
  `maelys_datalog_session_create_configured()` in `<maelys/datalog.h>`.
  Sessions snapshot configuration values. Capability constants and the execution
  fingerprint declaration now live in that consumer header; extension headers
  still expose them transitively. Backend descriptors and `session_create_ex()`
  use the separate backend ABI. Python Next no longer includes backend/IR headers
  or depends on the backend ABI. This is additive to consumer API v1.
- Additive opaque C facade getters for loaded-library capacities
  (`maelys_datalog_limit_get`) and all distinct derived IDB facts
  (`maelys_datalog_result_derived_fact_count`). Existing public struct layouts
  are unchanged; limits are append-only scalar keys.
- Experimental `bindings/python-next`, importing as `maelys_datalog_next`,
  compiles CFFI directly against the opaque facade. It buffers `add_fact()` and
  atomic `add_facts()` additions for one native batch, exposes immutable
  `Engine.limits` and `SolveResult.derived_fact_count()`, and keeps the existing
  Python binding separate. It is not a published replacement package.
- Python Next now exposes manifest loading with policy-local vocabulary opt-in,
  policy selection, reusable prepared sessions, policy and execution fingerprints,
  required capabilities and work-budget requests (explicitly unsupported by
  the current reference backend), Why-true/Why-false text, full native
  diagnostics, and result-owned raw terms. Engine handles enforce creating-thread
  use. Prepared sessions still solve complete batches, not incremental updates.

### Fixed

- Python-next bounds iterable staging by the EDB's configured fact capacity and
  warns about unclosed input buffers, sessions and results without performing
  native cleanup during garbage collection.
- Result release frees owned solver results without clearing them first, and
  resets only reusable metadata instead of the entire fact/provenance storage.
  New proof witnesses invalidate reused slots before any truncation path;
  allocator-guard tests also bound release-time bulk reset bytes.
- Opaque solve input diagnostics identify zero-based fact/term indices and the
  cause of predicate, arity, value and capacity failures instead of discarding
  the details as `invalid solve input`. Rejected native batches remain atomic
  and sessions can retry with corrected inputs.

### Changed

- **Text serialization break:** Why-false now starts with `MAELYS-DATALOG-v2`
  and `document=why-false`, replacing `MAELYS-DATALOG-WHY-FALSE-v1`.
  Consumers must dispatch using the document discriminator, not just the version
  line. All following bytes and statuses are unchanged; Why-true output is
  byte-identical. No source-language, C ABI, backend identity, policy/program/
  execution fingerprint or query-result change. Python-next returns the new
  native document unchanged. No legacy-output mode is provided.
- **Backend ABI 3:** direct `explain_true`/`explain_false` callbacks are replaced
  by `explanation_storage_requirements`, `explanation_prepare` and
  `explanation_write_text`. An explanation-capable backend must implement all
  three without allocation; ABI 1/2 descriptors and options are rejected, not
  reinterpreted. Rebuild providers against the new header and migrate callbacks.
  The existing consumer `result_explain_*_text` functions remain available as
  allocating convenience wrappers over the same preparation path. This ABI
  change leaves the consumer API version, language version and text formats
  unchanged; the separate Why-false envelope migration is described above. The
  reference name/semantic ID remain `reference` / `maelys.reference.v1`; the
  backend ABI number is not an execution-fingerprint input, so this ABI change
  does not change reference execution fingerprints at fixed program/options/
  profile. A third-party backend changing its semantic ID changes its fingerprint.
- Input EDB storage is now fixed-capacity: `storage_requirements`/`init` support
  caller-owned aligned storage without allocation; `create_with_capacity` uses
  one allocation and `create` reserves profile-bounded capacity. Append,
  batch append, count and clear never allocate or grow storage. Text capacity
  includes distinct names, symbols and their NUL terminators. Failed batches
  consume neither entries nor bytes. Python Next accepts optional
  `fact_capacity`/`text_capacity` budgets. The default text budget is now the
  native symbol pool plus registry names (40 KiB, not 5/10 MiB); repeated strings
  share storage. `INPUT_EDB_TEXT_BYTES` reports this bound through `limit_get`.
- Opaque sessions reuse bounded scratch storage for input conversion and
  external-backend canonical export. Reference/prepared sessions now reserve
  native and public results at initialization: solving and result release no
  longer allocate or free. Provenance stays preallocated; requested explanations
  can still allocate bounded workspaces. The one-live-result lease is unchanged.
  Hot-path libc qsort calls are replaced by a typed in-place introsort: ordered
  input fast path, logarithmically bounded stack and worst-case heapsort fallback.
  A whole-engine allocator-guard test disables allocation through repeated solves,
  queries, failed transactions and result release. Custom backends/callbacks,
  Python/CFFI allocations and libc internals are outside this guarantee.
- Python Next `Edb.add_fact()` / `add_facts()` now store inputs in the native
  opaque EDB instead of a persistent Python list. Total entry and individual
  string limits fail at insertion; policy-domain, declared-arity, symbol-pool
  and per-predicate limits remain solve-time checks. Batches stay atomic,
  successful solves still freeze Python EDB mutation, and existing calls remain
  valid. `len(edb)` and pre-solve `edb.clear()` expose native buffer operations.
  Explicit `edb.reset()` starts a new batch in the same storage after a successful
  solve without invalidating a live result or releasing its session lease.
- `scripts/publish-channel.sh` honours `CHANNEL_DRY_RUN=1`, set by
  `maelys-release rehearse --channel` (socle 0.42.0): it takes its real path
  up to the registry's write — assembly, the tarball as a file, the registry
  read — instead of returning early on a version the registry holds, and
  stops there. Its record for the channel marker drops `already_published`,
  which differed between a publication and its rehearsal by construction.
  The socle is pinned at v0.47.0, whose 0.46.1 makes the marker carry that
  record.

## 0.3.1 — 2026-09-12

### Fixed

- The npm channel of 0.3.0 never published: `scripts/publish-channel.sh`
  handed npm the tarball as `dist/maelys-dev-datalog-wasm-0.3.0.tgz`, which
  npm reads as the GitHub shorthand `owner/repo` and tries to clone over
  SSH. The path now starts with `./`. The GitHub release of 0.3.0 is
  complete and untouched; the channel job runs the script of the tag it
  publishes, so the remedy is this release, not a replay.

## 0.3.0 — 2026-09-11

### Changed

- Releases go through the `maelys-release` socle (v0.35.0): `release.yml` is
  rendered from `maelys-release.conf` (three native targets plus `wasm32`, the
  receipts under the manifest, the npm channel, the reviewer gate, the
  version header regenerated by `[cut] after-version`), the cut is
  `maelys-release cut` after the second-compiler gate of
  `scripts/release-gates.sh`, and the npm channel is
  `scripts/publish-channel.sh`, idempotent on a replayed tag.
  `package-release.sh` builds one target per run — `wasm32` installs the
  pinned emsdk itself — and writes one immutable
  `release-receipt-<target>.json` per target; what a channel published is
  recorded by the socle in `channel-<name>.json`, never in a receipt.
  `cut-release.sh`, the receipt merge and `--record-channel` are gone. This
  is the first release the socle's workflows publish.
- The MAELYS-DATALOG-v2 specification is licensed on its own terms: the prose
  under CC-BY-4.0, so it can be quoted, translated and derived from; the ABNF
  grammars and the `.dl` corpus beside it under MIT, because an implementer
  copies them into a parser or a test suite. The engine stays MPL-2.0.
  `LICENSING.md` states each part of the repository and names every
  document it engages publicly, `docs/validation.md` and
  `docs/release-engineering.md` included; the stale
  `docs/extension-sdk-validation.md` is removed.
- The repository follows the shared `maelys-release` conventions: managed
  instruction blocks in `AGENTS.md` and `CLAUDE.md` (CC-BY-4.0, from the
  socle), `SECURITY.md`, and `maelys-release check` verifying them in the
  shared CI job of `ci.yml`.

## 0.2.0 — 2026-09-10

### Added

- npm channel on GitHub Packages: `@maelys-dev/datalog-wasm`, assembled from the
  release's own attested WASM tarballs and published by the tagged workflow with
  the run's `GITHUB_TOKEN`. The npmjs.com channel never published: trusted
  publishing cannot create a package, so every tagged run since `0.1.0-alpha.2`
  ended on a 404.
- Four MIT-licensed, copyable extension starters, separate from the MPL working
  examples. Installed-SDK smoke tests cover registration and explicit rejection
  of unimplemented callbacks; engine and existing SDK licenses are unchanged.
- Composite SDK example: a `permit` frontend and its `exact_match` filter in one
  declaration, with end-to-end solving/proofs, explicit selection, dependency
  rejection, source locations and atomic-registration checks in native/WASM CI.
- Common extension declaration ABI v1 and opaque native contexts with atomic
  registration, immutable catalogues, named frontend/backend/planner selection
  and context-local filters. Existing global and typed APIs remain available;
  domains stay process-wide and manifest/binding selectors are unchanged.
- Four uniform standalone extension projects and an installed, test-only
  conformance kit, exercised against static/shared SDKs in both size profiles.
- Concurrent context isolation, retained-catalogue lifetime, registration
  rollback and compatibility regression coverage. Internal ruleset POD consumers
  must rebuild; public typed extension ABIs are unchanged.

### Changed

- Releases carry no `-alpha` suffix: the `0.` already states that the API may
  break between minor versions. `cut-release.sh` accepts `X.Y.Z` only, its
  CHANGELOG gate reads `## X.Y.Z — <date>`, and the npm dist-tag follows the
  series (`next` while `0.x`). This aligns the repository on the shared
  `maelys-release` conventions; the release mechanism stays its own.
- Directories are named after what they ship: `src/registry/` for the module
  registry, `modules/standard/` for the filters the engine ships through the
  SDK, `sdk/examples/` for third-party examples, `tests/fixtures/` for shared
  test material.
- The release receipt records a channel only after that channel published.
  `0.1.0-alpha.4` shipped a receipt asserting an npm package whose publication
  had failed, and that receipt feeds the public version line.
- A broken third-party apt source of the runner image no longer fails CI: the
  update reports, the install decides, and a missing package still fails loudly.
- WASM C boundary and JavaScript wrapper are grouped under `bindings/wasm/`;
  distributed filenames, exported functions and wrapper APIs are unchanged.
- Extension examples now live under `sdk/examples/`, alongside the conformance
  kit. Root `examples/` contains engine-usage sources only; its executable and
  macOS debug bundle are generated under `build/examples/`.

### Fixed

- The release published as `0.1.0-alpha.4` is marked as a prerelease, and its
  receipt no longer names an npm package that does not exist.
- Python validation replaces native libraries through fresh files when changing
  size profiles, avoiding macOS code-signature page-cache kills after rebuilds.
- WASM allocation tests resolve lazy Emscripten exports before installing
  instrumentation, preserving failure injection and exact allocation counts
  with the release toolchain. CI covers Emscripten 3.1.61 and 4.0.14 in both
  size profiles; engine and binding behavior are unchanged.

## [0.1.0-alpha.4] - 2026-09-06

### Added

- Backend ABI v2: optional EXPLAIN_FALSE capability and read-only Why-false text
  API, backed by the existing bounded reference diagnostic extractor. The naive
  backend returns UNSUPPORTED. ABI v1 backend descriptors must be rebuilt.
- Dedicated public MALFORMED_PROGRAM diagnostic for structurally invalid IR.
- Public validated program IR, explicit per-load frontends, source locations and
  per-session solver backends with capability negotiation and atomic failure.
- Independent public-only arrow-language and naive positive-Datalog examples,
  including recursive differential tests and typed IR round-trip validation.
- Separate compiled-program and execution fingerprints covering domain/schema,
  query restrictions, frontend/backend semantic identities and execution options.
- Versioned public C SDK for separately compiled string-filter and join-planner
  modules, with bounded startup registration and immutable module identities.
- Installed-SDK consumer tests, static/shared integration tests, callback-error
  and budget checks, and cross-process semantic fingerprint tests.
- Validation matrix (`docs/validation.md`): every native test in both size
  profiles under ASan/UBSan, out-of-tree installed-SDK consumers with C11/C++17
  headers and opaque-handle rejection, the real Python and Node/WASM wrappers in
  both profiles, and bounded fuzz smokes, all wired into CI.

### Changed

- Standard inline compilation now uses the generic frontend pipeline, with one
  common validation pass and a compiled-program fingerprint cached at finalization.
  The reference backend reuses the runtime's prepared session and materialized
  inputs; canonical public facts are only produced for external backends. Legacy
  identity/proof transcripts have SMALL/LARGE regression goldens; grammar, solver
  algorithm and language bindings are unchanged.
- Diagnostics keep their historic order: when a later clause fails to parse, an
  earlier clause-local error (unsafe variable, base predicate in a rule head,
  rejected filter pattern) is still the one reported, and stratification is
  still checked after the last clause. A pattern rejected by a filter module is
  now located at the end of its clause rather than after the pattern token.
- Policy identity follows the frontend descriptor the host selected: only the
  built-in descriptor keeps the source-hash authority; a copied descriptor that
  wraps the standard lowering carries the extended identity, as before.
- The opaque native C session API dispatches through the reference adapter by
  default. Existing source authority fingerprints, results and proof formatting
  are preserved; legacy/Python/WASM entrypoints remain on the reference engine.
- Binding safety, structural checks and stratification are shared by all
  frontends. No parser hooks or mutable grammar registry are introduced.
- Standard string filters now live in `modules/standard/` and use the same SDK
  as external modules; the default behavior and standard fingerprints remain.
- Extended policies bind filter/planner semantics into their executable identity
  after source integrity verification. Module failures remain fail-closed.
- All build variants use shared source manifests. Public CMake include paths no
  longer expose private engine headers; native packages include the module SDK.

- The `MAELYS-DATALOG-WHY-FALSE-v1` text is part of the public explain-false
  contract: limit hits are named (`none`, `candidate-rules`, `substitutions`,
  `depth`, `diagnostics`, `filter-cost`) instead of a raw bitmask, and `?N` /
  `binding=N` are documented as rule-local IR variable ids. The reference's
  bounds are fixed in backend ABI v2.

### Fixed

- Native and npm packages preserve the vendored yyjson license notice.

## [0.1.0-alpha.3] - 2026-09-03

### Fixed

- The WebAssembly build links `maelys_datalog_filter.c`, which the native
  builds already compiled; the release workflow of `v0.1.0-alpha.2` failed
  on its undefined filter symbols, so that tag has no release.

## [0.1.0-alpha.2] - 2026-09-03

### Changed

- Relicense from MIT to the Mozilla Public License 2.0, the license of every
  Maelys repository. The vendored `yyjson` keeps its MIT license. No code
  change.

## [0.1.0-alpha.1] - 2026-07-30

### Added

- First public alpha release of the bounded deterministic Datalog engine.
- Native C11 API and Python, JavaScript, WebAssembly, and WASI bindings.
- Semi-naive fixed-point evaluation with stratified negation.
- Bounded `SMALL` and `LARGE` memory profiles.
- Policy identity, diagnostics, proof records, and decision receipts.
- Public documentation, contribution guide, security policy, and CI workflow.

[Unreleased]: https://github.com/maelys-dev/maelys-datalog/compare/v0.2.0...HEAD
[0.1.0-alpha.4]: https://github.com/maelys-dev/maelys-datalog/releases/tag/v0.1.0-alpha.4
[0.1.0-alpha.3]: https://github.com/maelys-dev/maelys-datalog/releases/tag/v0.1.0-alpha.3
[0.1.0-alpha.2]: https://github.com/maelys-dev/maelys-datalog/releases/tag/v0.1.0-alpha.2
[0.1.0-alpha.1]: https://github.com/maelys-dev/maelys-datalog/releases/tag/v0.1.0-alpha.1
