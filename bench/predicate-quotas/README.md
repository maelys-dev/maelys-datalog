# Individual predicate ceilings (A2.1)

The [proposal](../../docs/proposals/predicate-session-quotas.h) describes
two C entry points under review. Neither is installed. Run
`sh bench/predicate-quotas/check.sh /absolute/sdk/prefix` with each profile.
The C11 model uses real program metadata and implements admission locally.
It does not exercise the solver, allocate a session with overrides or measure
stack use. CI repeats the model and the C++17 header check on installed SDKs.

## Individual ceilings

| Profile | Default per dynamic relation | Proposed range | EDB pool | IDB pool |
| --- | ---: | ---: | ---: | ---: |
| SMALL | 64 | 0–128 | 1,024 | 1,024 |
| LARGE | 256 | 0–256 | 2,048 | 2,048 |

Only the SMALL reference path is in scope for the first experiment.
A missing entry inherits the default. A zero entry forbids facts. A ceiling
does not reserve space. No sum check applies in this mode. Each successful
insertion consumes space only in its own pool. Lowering an IDB ceiling
cannot create room in the EDB. A session with E = 96 and member/2 = 128
still rejects a raw batch of 97. A raised ceiling gives no memory, latency
or dictionary guarantee.

Synthetic group example, with no application policy or user data:

| Role | Relation ceilings |
| --- | --- |
| EDB | group/1 = 1, member/2 = 128, role/3 = 128, request/4 = 1 |
| EDB | invited/2 = 32, banned/2 = 32, muted/2 = 32, setting/3 = 8, blocked/2 = 64 |
| IDB queries | allow/4 = 1, deliver/1 = 128 |

For a rank comparison, bind the group, actor and target from the request.
Materializing all unequal-rank pairs can overflow even when each input
fits. Both profiles still have 512 symbols and 32 KiB of interned text,
including the vocabulary of the program. Raising member/2 alone cannot
accommodate 1,024 distinct member names.

### Enforcement and compatibility

- Keep E (raw submitted facts before deduplication) and D (all distinct
  derived facts including helpers) independent. Preserve the EDB check
  before duplicate detection, the IDB check after deduplication and the
  separate bounds on retained inputs and window events. At capacity a
  repeated EDB row can fail even when the analogous IDB derivation succeeds.
- Audit ordinary and indexed insertion, batch admission, final recount,
  retained materialization, IDB union and insertion, emission and diagnostics.
  In the reference solver the COUNT and SUM arrays already accommodate
  max(128 policy facts, 64 dynamic facts) in SMALL. Validate both aggregate
  and negative-explanation paths. Do not increase either array.
- The configuration copies keys. Planning, caller initialization and owning
  creation check the selected program independently. After admission the
  session owns its index-ordered limits. Default-only entries still need
  key validation. Clearing, omission, an empty table and all defaults have
  the same execution fingerprint. Changing one effective limit changes it,
  regardless of request order. Policy authority never changes.
- A wrapped provider may size itself for the default in program_info.
  Reject raised requests before even its storage callback. In this initial
  design reject all nonempty tables on external providers. The host could
  enforce lower bounds on materialized inputs and complete emitted IDB,
  but it cannot constrain private intermediate work or ensure identical
  failure timing, diagnostics and abort semantics through ABI 5/6/7.
  Evaluate host-only reductions separately before promising that behavior.
  No explicit selection is silently redirected to the reference provider.

### Note for CLI maintainers

Without a session, program_info.max_facts_per_predicate and
limit_get(MAX_FACTS_PER_PRED) describe the default profile. Label
`analyze` estimates accordingly. Two independently raised SMALL relations
admit up to 128 × 128 candidate pairs instead of 64 × 64, four times the
default product. This is a pair bound, not an output cardinality. A
session-aware analysis needs the effective ceiling on each side and on
the head via the proposed accessor. Compiled facts retain their own count.

## Guaranteed reservations (future design only)

Make this a separate explicit mode. A configured bound q reserves q slots
and caps the relation at q. Omitted relations keep their individual default
and share only the residual. For each pool independently, start with its
effective capacity and subtract each reservation after checking it fits.
Reject a negative residual before callbacks. Do not lend unused reservations.
For E = 1,024, member = 128, role = 128 and request = 1, unreserved input
relations share 767 raw slots. D is unaffected. Policy facts are outside
these reservations. Dictionary, work, vocabulary and window bounds continue
to apply. Reserving slots alone never guarantees solve success.

A partition of counts suffices for the two contiguous pools. For direct
input charge raw rows, including duplicates, to the reserved relation or
the residual. Also preserve the existing materialized EDB guard. For
retained/window snapshots account for the canonical input actually supplied
to solve, separately from raw event bounds. Charge a new IDB tuple once
after duplicate checks. Track the unreserved total of each pool in the
candidate. Discard failed candidates and commit counters with their bank.
For removal, replacement and expiry recompute from the candidate or apply
checked reversible deltas. A failure must preserve the previous bank,
dictionary, generation, cursor, watermark and leases. Explicit default
reservations have semantic weight here. Include mode and presence in
execution identity even for those defaults.

Illustrative incremental storage for 128 predicates, excluding existing
fact arrays, config key copies and allocator metadata:

- An index-ordered dense ceiling table takes 128 bytes in SMALL or 256 in
  LARGE, where 256 must be representable. A 16-byte presence bitmap
  distinguishes an explicit reservation at the default from omission.
- Two residual bounds and two unreserved-use counters per bank cost
  (2 + 2 × banks) × sizeof(size_t). Existing IDB counts suffice. Raw EDB
  usage may need a separate uint16_t[128] per bank (256 bytes), since
  materialized counts discard duplicates. Both raw pool maxima fit uint16_t.
- With two banks, 64-bit size_t and separate raw counts the subtotal is
  704 bytes SMALL or 832 LARGE. With 32-bit size_t it is 680 or 808.
  Allow up to alignment minus one per independently placed block. A plan
  must charge actual aligned offsets. Rebuilding the counts trades a linear
  pass over the snapshot for less persistent state. Measure both the
  transaction path and the setup cost before choosing.

No reservation mode or related fingerprint extension is implemented here.
