# Maelys Datalog Python binding

Backend ABI 5 preparation/acceptance ships in 0.11.0. This binding
exposes no backend descriptors. The fixed-capacity API additionally uses the
installed `<maelys/datalog_resources.h>` contract (0.14.0). Retained input uses the installed
`<maelys/datalog_inputs.h>` contract (0.16.0); build this source binding
against its matching SDK, including the JSON v1 projection in
`<maelys/datalog_explanations.h>`.

`maelys_datalog` is the single Python binding. From the 0.10.0 migration onward,
it uses the implementation developed as `python-next`, directly through public
`<maelys/datalog.h>` and `libmaelys_datalog_shared`. The old native-object shim
and the `maelys_datalog_next` import are removed, with no compatibility layer.
See [migration from V1](#migration-from-v1-0100) before updating an application.

The binding requires consumer API 2. Backend ABI numbers, native structures and
extension descriptors are not part of its Python interface. The reference
backend is selected by the native session API. Python/CFFI conversions and
objects allocate; this is not a zero-malloc Python binding.

Direct policy-identifier lookup through `maelys_datalog_policy_id()` is currently
a C consumer convenience. This binding does not expose that borrowed-string
accessor through CFFI or a Python `Ruleset` method.

## Install a precompiled release wheel

Starting with the next release after 0.17.0, the GitHub Release assets include
one `maelys_datalog-VERSION-cp310-abi3-PLATFORM.whl` per native platform.
Download the wheel for your platform, keeping its filename, or copy its asset
URL into `WHEEL_URL` and install it directly:

```sh
python3 -m venv .venv
.venv/bin/python -m pip install --only-binary=:all: "$WHEEL_URL"
# A downloaded .whl path works in place of "$WHEEL_URL".
```

Supported wheels: CPython 3.10–3.15 with the GIL, Linux x86_64/ARM64 with
glibc 2.28 or newer, and macOS ARM64 13.0 or newer. PyPy, free-threaded Python,
musl/Alpine, Windows and macOS Intel are not covered. The wheel filename and
Python metadata make pip reject incompatible interpreters/platforms. Python's
minor-version stable ABI (`abi3`) is audited and each declared CPython version
installs the same wheel in CI. There is no install/import compilation, SDK
search, download hook or fallback to another profile.

Each wheel contains both SMALL and LARGE native engines, statically linked
into isolated CFFI extensions. The existing `maelys_datalog` API is unchanged.
SMALL is the default; select LARGE **before the first import**, once per
interpreter:

```sh
MAELYS_DATALOG_PROFILE=large .venv/bin/python app.py
```

Changing the environment after import does not change the selected profile;
loading the other private extension is refused. This keeps the existing
one-profile-per-interpreter contract. The selector is specific to wheels;
source builds still use their explicitly installed SDK profile.

`cffi` remains a declared runtime dependency, which pip obtains as a binary
wheel from its configured package index. For offline installation, download
that dependency and its dependencies into a wheelhouse as well. The Maelys
wheel itself is hosted on GitHub Releases; no PyPI account or package channel
is needed. Release receipts, SHA256SUMS and provenance cover the `.whl` bytes.
Historical releases, including 0.17.0, are not modified retroactively.

The wheel builds fresh installed Release/PIC SDKs. This differs from the
historical Debug native SDK archive and does not establish a performance gain.
Python/CFFI conversions and objects still allocate.

## Public constructors and returned objects

The 0.22.0 compatibility baseline covers the public constructors. The table
includes the current additive options. Exported types in `__all__` are available
for annotations, inspection and exception handling. The table identifies the
supported ways to construct or obtain them.

| Type | Public construction or access |
| --- | --- |
| `Engine` | `Engine()` |
| `Edb` | `Edb(ruleset, *, fact_capacity=None, text_capacity=None, policy_index=None)` or `ruleset.edb(...)` |
| `Predicate` | `Predicate(name, arity, flags)` or its named class methods |
| `SessionCapacities` | `SessionCapacities(input_facts=None, derived_facts=None, symbols=None, text_bytes=None)`; normalized values also come from `session.capacities` |
| `InputBase` | `InputBase(incarnation, generation)` with exact unsigned 64-bit integers; current tokens also come from `inputs.base` |
| `Ruleset` | Returned by `engine.load_inline_ruleset(...)` or `engine.load_manifest(...)` |
| `Session` | Returned by `ruleset.prepare(...)` |
| `SessionInputs` | Returned by `session.inputs(...)`; direct construction is token-guarded and unsupported |
| `SolveResult` | Returned by `session.solve(...)` or `ruleset.solve(...)` |
| `Limits` | Read from `engine.limits` |
| `ProgramCounts` | Returned by `ruleset.program_counts(...)` |
| `Diagnostic` | Read from `error.diagnostic` |
| `ResultTerm` | Returned inside `result.enumerate_raw(...)` |
| `MaelysDatalogError` | Raised by binding operations; inspect `.status`, `.diagnostic` and `.operation` |

Only the first five types have public constructors. The remaining constructors
are internal, including the ones Python generates for frozen dataclasses.
They may be callable at runtime, but calling them directly is unsupported and
their signatures are outside the compatibility baseline. Obtain those objects
through the documented routes above: snapshots describe native state, and raw
result terms carry the lifetime of their owning result. `frozen=True` describes
immutability; it does not grant public construction.

Constructing an `InputBase` does not create a current attachment token. Native
operations still reject a foreign or stale incarnation/generation pair.

`Status`, `Capability` and `ExplanationKind` are enums. Their documented members
and conversion from a represented native value follow their enum contracts;
they are not resource constructors in this table.

## Fixed session capacities

`ruleset.prepare(capacities=SessionCapacities(input_facts=16,
derived_facts=32, symbols=32, text_bytes=2048))` selects exact native quotas.
Omitted fields use the loaded profile's default; zero is an exact bound.
`session.capacities` returns the normalized values. The same option exists on
the convenience `ruleset.solve` path. Requests above the loaded profile or below
the program's rooted dictionary are refused; quotas never grow at solve time.

E counts raw dynamic input facts before deduplication, D includes auxiliary IDB
relations, and S/T include program symbols and their NUL-terminated text.
Compiled policy facts do not consume E. The input `Edb` builder has its own
storage capacities, independent of a session's execution quotas. A rejected
transaction publishes no result and the session is reusable.

The default call without `capacities` preserves its native constructor and
execution fingerprint. An explicit vector equal to defaults has that same
fingerprint. Other vectors bind their normalized quotas into a versioned
fingerprint. Only FIXED is exposed; there is no allocator or elastic mode.
Python objects, conversions and CFFI still allocate. The actual native storage
plan includes fixed dictionary/index/provenance reservations as well as sized
E/D payloads; smaller S/T do not currently shrink those reservations.

## Retained input transactions (0.17.0)

Attach once to a prepared session **before its first successful solve**:

```python
with ruleset.prepare(explanations=3) as session:
    with session.inputs(fact_capacity=64, addition_capacity=8,
                        removal_capacity=8, symbols=["alice", "bob"]) as inputs:
        base = inputs.base
        with inputs.replace(base, [("seed", ["alice"])]) as result:
            print(result.contains_fact("allow", ["alice"]))
        # Use the committed base, after releasing the preceding result.
        with inputs.apply(inputs.base, added=[("seed", ["bob"])],
                          removed=[("seed", ["alice"])]) as result:
            print(result.contains_fact("allow", ["bob"]))
```

The example assumes a domain with EDB `seed/1`, query IDB `allow/1`, and rule
`allow(X) :- seed(X).`. `SessionInputs.replace(base, facts)` supplies the complete
dynamic input. `apply(base, *, added=(), removed=())` supplies changes to the
committed set; additions win over removals of the same fact, duplicate facts
collapse and removing an absent fact does nothing. Compiled policy facts remain
separate. Every successful call, even an empty delta, returns a leased result and
advances the generation. These are immediate solve-and-commit operations, not a
multi-call builder with a later commit.

`InputBase(incarnation, generation)` is an immutable pair of exact unsigned
64-bit integers. Pass the base from which you computed the batch. A stale or
foreign token fails with `INVALID_STATE`; the binding never substitutes a fresh
token or retries. `inputs.base` is read-only. Attachments with the same options
have the same execution fingerprint, but different incarnations. The fingerprint
includes the capacities and vocabulary, not the changing input or base.

`fact_capacity` defaults to the session's input quota E; the two batch capacities
default to `fact_capacity`. Zero is an exact bound. Replacement and batch bounds
count raw entries before deduplication; the committed set must fit the fact
capacity and the session quotas. Explicit add/remove capacities can exceed E up
to the loaded build's input ceiling. No bound grows or falls back to the heap.
Vocabulary consists of program symbols plus `symbols`, frozen at attachment;
empty strings are permitted. Unknown added/replacement symbols are rejected;
an unknown removed symbol denotes an absent fact, after record validation.

Both batches are converted before calling C. Conversion, capacity, domain,
solver and stale-base failures preserve committed facts and the base. Release
the preceding result before another transaction or `inputs.close()`; copied
explanation strings need no further release. Closing the session closes its
result, then attachment. Ordinary `session.solve(edb)` is unavailable while
attached. Detaching restores the execution fingerprint, but does not reset the
session's successful-solve history; prepare a new session to attach again after
a successful transaction. The session's existing thread confinement applies.

The binding owns an aligned attachment allocation until close. Python/CFFI
batch arrays, text conversions, results and explanation strings still allocate.
The native attachment operation and prepared transaction path use fixed storage;
this does not make Python allocation-free or the reference solver incremental.
See the binding transaction contract
for the shared semantics and qualification scope.

## Build

Python 3.10+, CFFI, setuptools, a C11 compiler, and CMake 3.16+ are required.
Build and install one native SDK, then compile the binding against that prefix:

```sh
python3 -m venv build/python-venv
build/python-venv/bin/python -m pip install cffi setuptools pytest
cmake -S . -B build/cmake-small
cmake --build build/cmake-small --parallel 4
cmake --install build/cmake-small --prefix "$PWD/build/sdk-small"
build/python-venv/bin/python bindings/python/build_cffi.py \
  --sdk-prefix "$PWD/build/sdk-small"
MAELYS_DATALOG_SDK_PREFIX="$PWD/build/sdk-small" \
MAELYS_DATALOG_EXPECT_PROFILE=small PYTHONPATH=bindings/python \
  build/python-venv/bin/python -m pytest -q tests/python
```

For LARGE, use separate CMake and installation directories, configured with
`-DMAELYS_DATALOG_PROFILE_LARGE=ON`, and set `MAELYS_DATALOG_EXPECT_PROFILE=large`.
Rebuild CFFI and start a fresh interpreter whenever changing the SDK/profile.
Never mix libraries from different revisions or profiles in one interpreter.
The SDK prefix must contain matching headers and library from one installation;
`--engine-dir`, `--build-dir`, the CMake shim option and shim target are removed.

`build_cffi.py` copies the installed shared library next to the Python module,
using a fresh inode, and writes the extension into
`bindings/python/maelys_datalog/`. Temporary C compilation files are under
`bindings/python/build/`. This remains the native source-build path. The release
wheel builder reuses the same CFFI declarations against installed static PIC
SDKs, without changing the ordinary shared-SDK consumer or its measurements.

CI uses `tools/check_python_binding.sh BUILD_DIR PYTHON small|large`. It installs
into a fresh prefix, copies the Python package and tests outside the repository,
clears ambient C include/library search paths, and compiles and tests there.
There is no checkout fallback or optional parity skip. Tests verify the loaded
profile, known expected facts/text, ownership, errors, input atomicity, prepared
sessions and explanations on SMALL/LARGE. Negative compilation controls reject
API 1 and 3 while retaining the same layouts, so they exercise the version guard
itself. The domain registry is process-wide
and bounded, so tests and applications reuse identical declarations.

## Migration from V1 (0.10.0)

The import remains `maelys_datalog`. Applications using the experiment change
`from maelys_datalog_next ...` to `from maelys_datalog ...`. Update all callers in
one step; neither old implementation nor forwarding import is retained.

| Previous interface or behavior | Single binding |
| --- | --- |
| `Predicate(..., kind_flags=...)`, `.kind_flags` | `Predicate(..., flags=...)`, `.flags`, or the named declaration constructors below |
| `BuildLimits` | Immutable `Limits`, read from `engine.limits` |
| `Term.symbol_id`, `ruleset.intern_symbol`, `ruleset.symbol_text` | Pass `str`, `int`, `bool` values; symbols are resolved by the native session |
| `Term.integer(n)`, `Term.boolean(b)` | Pass `n`, `b` directly |
| `InputTerm`, `ResolvedTerm`, `Fact`, `RawFact`, native `TERM_*` constants | Use `str \| int \| bool`, tuples of those values, or `ResultTerm` for raw result views |
| `enumerate_predicate_facts_raw()` | `enumerate_raw()`; each `ResultTerm` belongs to one live result, and is never an input term |
| `explain_fact_text()` | `explain_true()`; add `explain_false()` for bounded Why-false |
| Absent Why-true returns `None` | Known vocabulary but no derived fact returns canonical text with `status=not-derived`; an unknown symbol raises `Status.NOT_FOUND` |
| `C.ERR_*`, `DomainAlreadyRegisteredError`, `DomainRegistryFullError` | Catch `MaelysDatalogError`, compare `.status` with `Status`; conflicting domains are `INVALID_FIELD`, a full registry is `PAYLOAD_TOO_LARGE` |
| Domain registry discovery through the shim | Register identical declarations again; registration compares and copies through the native public API |
| Shared ruleset symbol lock | Each Engine and all its handles stay on their creating thread; create a separate Engine inside each worker |
| Destructors free native handles | Explicit `close()` or context managers; garbage collection only warns and does not free native resources |
| EDB mutation permanently frozen after solve | Frozen until explicit `reset()`; repeated solves remain valid and existing results are independent |

For the current timing of input errors, see
[migration for validation at append](#migration-for-validation-at-append).
A prepared session allows only one live result. Close it before the next solve.
Convenience `ruleset.solve(edb)` creates a separate session for each result and
therefore allows multiple live results. Both paths evaluate the full batch.

Ground queries still cover query-capable policy, EDB and IDB facts; enumeration
covers derived IDB facts only. An unknown query string returns `False` without
interning, while invalid predicates remain errors. Explanations preserve native
text, including truncation. Resolve or copy result terms before closing their
result; copying a numeric symbol ID into another result has no portable meaning.

```python
from maelys_datalog import MaelysDatalogError, Status

try:
    engine.register_domain("documents", predicates)
except MaelysDatalogError as error:
    if error.status == Status.INVALID_FIELD:
        raise RuntimeError("conflicting domain declaration") from error
    raise
```

## Example

```python
from maelys_datalog import Engine, Predicate

predicates = [
    Predicate.edb("user", 1),
    Predicate.edb("owns", 2),
    Predicate.edb("delegated", 2),
    Predicate.edb("blocked", 1),
    Predicate.idb("can_read", 2),
    Predicate.idb_query("has_any_document", 1),
    Predicate.idb_query("allow", 2),
]
policy = """
can_read(User, Doc) :-
    owns(User, Doc) or delegated(User, Doc),
    not(blocked(User)).
has_any_document(User) :- owns(User, _).
allow(User, Doc) :- user(User), can_read(User, Doc).
"""

with Engine() as engine:
    print(engine.limits.max_edb_facts)
    engine.register_domain("documents", predicates)
    ruleset = engine.load_inline_ruleset("documents", "documents.main", policy)
    edb = ruleset.edb()
    edb.add_fact("user", ["alice"])
    edb.add_facts([
        ("user", ["bob"]), ("user", ["mallory"]),
        ("owns", ["alice", "roadmap.pdf"]),
        ("delegated", ["bob", "roadmap.pdf"]),
        ("owns", ["mallory", "roadmap.pdf"]),
        ("blocked", ["mallory"]),
    ])
    result = ruleset.solve(edb)
    print(result.contains_fact("allow", ["alice", "roadmap.pdf"]))   # True
    print(result.contains_fact("allow", ["bob", "roadmap.pdf"]))     # True
    print(result.contains_fact("allow", ["mallory", "roadmap.pdf"])) # False
    print(result.derived_fact_count()) # 6: 2 can_read + 2 has_any_document + 2 allow
```

The declaration constructors match the C convenience initializers added in 0.4.0:

| C declaration | Python declaration | Flags |
| --- | --- | --- |
| `MAELYS_DATALOG_EDB(name, arity)` | `Predicate.edb(name, arity)` | `EDB` |
| `MAELYS_DATALOG_EDB_QUERY(name, arity)` | `Predicate.edb_query(name, arity)` | `EDB \| QUERY` |
| `MAELYS_DATALOG_IDB(name, arity)` | `Predicate.idb(name, arity)` | `IDB` |
| `MAELYS_DATALOG_IDB_QUERY(name, arity)` | `Predicate.idb_query(name, arity)` | `IDB \| QUERY` |
| `MAELYS_DATALOG_POLICY_FACT(name, arity)` | `Predicate.policy_fact(name, arity)` | `POLICY_FACT` |
| `MAELYS_DATALOG_POLICY_FACT_QUERY(name, arity)` | `Predicate.policy_fact_query(name, arity)` | `POLICY_FACT \| QUERY` |

They construct immutable `Predicate` values; they do not register or validate a
domain. `Engine.register_domain()` retains its existing validation and error
behavior. `QUERY` is an additional permission, not an origin of facts; a
query-only declaration is rejected when a policy loads its predicate registry
(registration itself stores the flags). EDB facts come from request inputs, IDB
facts from rule evaluation, and POLICY_FACT facts from trusted policy source.
The `_query` suffix does not change that origin or authorize input injection.
`Predicate(name, arity, flags)` and all `PRED_*` constants remain available for
explicit declarations of the same six combinations. Unlike the C initializers,
Python constructors allocate ordinary Python objects.

One `ruleset.solve()` creates one opaque session and result. Several results can remain
open together because they do not share a session. `Engine.close()` closes
its results, sessions, input EDBs, and policy handles in that order.

## Native EDB additions, one complete solve

```text
add_fact(predicate, terms) ──┐
                            ├── owned opaque C input EDB
add_facts(iterable) ─────────┘          │
                                      ▼
                              ruleset.solve(edb)
                                      │
                         session_solve_edb(session, edb)
                                      │ one complete native solve
                                      ▼
                           opaque session → result
```

With an append policy, `add_fact()` checks each new predicate name and arity
through the batch path. After a successful append, the `Ruleset` remembers
that pair for the selected policy. All EDBs using that policy on the same
`Ruleset` can then append the pair directly, even after the first EDB closes.
Each policy has a fixed vocabulary, so `clear()` and `reset()` preserve these
checks. Each policy caches at most one pair per declared EDB predicate.
If the cache cannot grow after an append, the fact stays committed and a
later call checks the pair again. Without an append policy, `add_fact()`
always takes the direct path and never touches the cache.

Term values and available storage are checked on every call. Each EDB owns
its facts and enforces its own limits.

`add_facts()` accepts an iterable of `(predicate, terms)` pairs, including a
generator. It stages the full batch and checks it against the selected append
policy, if any, before one atomic native append. It bypasses the Python cache.
After a successful append, C owns the copied predicate names and UTF-8 symbol
bytes. Changing the caller's term lists leaves the EDB intact. Integers and
booleans are copied by value.

Staging uses this EDB's actual `fact_capacity`, not the profile maximum. A
capacity-four EDB rejects a five-item iterator before calling native code,
consuming at most the fifth item to detect overflow, never a sixth. For a batch
within that bound, native append checks remaining capacity atomically, including
facts already present. The configured capacity bounds staging even when fewer
slots are free.

Python type errors, malformed pairs, integers outside int64, embedded NULs,
failed iteration, native storage-limit failures and Python/CFFI allocation
failures during staging leave the batch out of the EDB. Earlier successful
additions remain. Empty batches are allowed while the EDB is mutable. Iterator
side effects outside the batch are not rolled back.

`len(edb)` counts stored entries before deduplication. `edb.clear()` empties an
unsolved EDB, including after a rejected solve. `edb.close()` frees it and is
idempotent.

| Operation | Checks / effect |
| --- | --- |
| `add_fact()` / `add_facts()` | Check representation and buffer limits. With an append policy, check predicate names, declared arities and EDB eligibility before copying the batch to native storage. |
| `solve()` | Check all buffered facts against the policy selected for execution and enforce solve-time quotas, including symbol and per-predicate bounds. Canonicalize and evaluate the whole input. |
| Successful solve | Result leases the session's reserved evaluation state. Python freezes that EDB for mutation until an explicit `reset()`. |
| `reset()` on an EDB | Start a new empty input batch in the same storage, including after a successful solve. Existing results are unaffected. |
| `close()` on an EDB | Free input storage; existing results remain valid. Parent `Ruleset`/`Engine` closure also frees EDBs. |

Solving the same EDB again obtains another result lease. A reusable session still
permits only one live result at a time. An input rejection publishes no result.

The C facade exposes `maelys_datalog_input_edb_create/add_fact/add_facts/count/clear/free`
and `maelys_datalog_session_solve_edb()`. Unlike Python's convenience lifecycle,
the C buffer is not frozen by solve: it may be cleared, changed or freed once
the call returns. C callers serialize access to each handle. The old array-based
`maelys_datalog_session_solve()` remains supported; old core EDB names and symbols
are unchanged. No private header is required.

### Migration for validation at append

In the 0.22.0 contract, vocabulary errors surfaced at `solve()`. With one
enabled policy, `ruleset.edb()` now selects it automatically for both
`add_fact()` and `add_facts()`. In a multi-policy ruleset, pass
`policy_index=i` to select an enabled policy by its zero-based index. Omitting
the index or passing `None` on an empty or multi-policy ruleset keeps vocabulary
validation at solve.

- Handle `MaelysDatalogError` around the append as well as the solve. For a
  rejected append, the binding sets `.operation` to `add_fact` or `add_facts`
  on errors it raises with this type. Conversion and iterator errors can raise
  other exceptions.
- For an undeclared predicate, wrong declared arity or ineligible EDB predicate
  rejected at append, the diagnostic index is zero-based within that call's
  batch. The hint confirms that no facts from that batch were appended.
  An indexed input error at solve refers to the complete EDB.
- Correct or discard a rejected batch before retrying the append. The entire
  rejected batch is absent and previously buffered facts are preserved. A
  mutable EDB accepts a corrected batch directly.
- Keep the solve handler for quotas and input checked against the execution
  policy, which can differ from the append policy. When an error occurs at solve,
  the buffered facts remain. Use `clear()` on a mutable EDB or `reset()` to
  clear an EDB frozen by an earlier successful solve.

### Fixed input-storage budgets

The native input buffer does not allocate while appending or clearing facts.
Its facts and copied strings share one fixed-capacity allocation made when
`ruleset.edb()` constructs it. Specify smaller budgets when known:

```python
edb = ruleset.edb(fact_capacity=64, text_capacity=8192)
edb.add_fact("owns", ["alice", "doc.pdf"])
```

`text_capacity` counts bytes for distinct predicate names and symbols, including
their terminating NULs. Repeated strings share storage, even across predicate
names and term values. Exceeding either budget raises an error without changing
the EDB. `clear()` empties an unsolved buffer; `reset()` also ends the mutation
freeze after a successful solve. Neither operation wipes old bytes. There is no
growth or fallback allocation.

The default entry budget is the loaded profile's maximum EDB fact count. The
default and maximum text budget is `engine.limits.input_edb_text_bytes`: 40 KiB
in the current SMALL and LARGE profiles (32 KiB of native symbol storage plus
8 KiB for predicate names), not a worst-case string allocation per fact. Smaller
explicit budgets are supported. Solve validates the execution policy and assigns
deterministic result symbol IDs. Storage sharing keeps native IDs private.

For repeated requests, create the input buffer and a prepared session once:

```python
# Reuse the document policy from the example above.
edb = ruleset.edb(fact_capacity=64)
with ruleset.prepare() as session:
    for user, document in [("alice", "roadmap.pdf"), ("bob", "notes.pdf")]:
        edb.reset()
        edb.add_fact("user", [user])
        edb.add_fact("owns", [user, document])
        with session.solve(edb) as result:
            print(result.contains_fact("allow", [user, document]))
edb.close()  # Engine.close() also cleans up any remaining buffers.
```

```text
Initialize once: input arena + session scratch + result/provenance workspace
                               │
          reset → append → solve → query → close result
            ▲                                  │
            └────────── reuse storage ──────────┘
```

The reference backend performs no engine-owned allocation or free along that
native loop. A session permits only one live result: closing it releases the
lease, not the reserved workspace. Resetting the input cannot alter an existing
result, but does not release that lease either. `ruleset.solve(edb)` remains a
convenience that creates a new session per call; use `prepare()` for reuse.

Default preparation calls the public native constructor directly. Sessions share
the engine-owned immutable compiled policy; each owns its transaction dictionary
and reserved results. Closing a convenience result frees its session immediately,
without retaining an inactive session. Python/CFFI conversions still allocate.

Python itself and CFFI still allocate objects and temporary conversion arrays.
Policy/session initialization, custom backends and callbacks have separate
allocation behavior. By default, explanations use a Python-owned CFFI workspace
and text buffer, with no reference-engine heap allocation during preparation or
writing. The optional `prepare(explanations=...)` mode reserves that workspace
once in the native session instead; Python still allocates the text buffer.
This is **not** a
zero-malloc Python binding or a guarantee about allocations inside libc.
For native callers requiring a completely allocation-free input lifecycle,
`maelys_datalog_input_edb_storage_requirements()` plus `maelys_datalog_input_edb_init()`
accept aligned caller-owned memory. `create_with_capacity()` is the optional
one-allocation convenience path, and both use the same append implementation.

The CFFI utility `maelys_datalog_input_edb_view()` borrows the ordered raw input
entries, including duplicates. Its array and strings are read-only and must not
be used after a successful mutation or close of the EDB. It is not a Python
iterator or an owning copy. The native last-N window API is in a separate header
and is not yet exposed as a Python wrapper.
The CFFI utility `maelys_datalog_input_edb_text_usage()` reports interned
predicate/symbol bytes including NUL terminators and the configured text capacity.
Repeated strings share storage; rejected appends preserve usage and clear resets
it to zero. This measures input text only, not native session or Python memory.

For example, after one valid buffered fact:

```python
edb.add_fact("owns", ["alice", "doc.pdf", "extra"])
result = ruleset.solve(edb)  # raises MaelysDatalogError
```

The native diagnostic is carried into `error.message`:

```text
Invalid fact at index 1: owns expects 2 arguments, received 3.
```

At solve, fact indices are **zero-based across the complete EDB**, not relative
to the last `add_facts()` call. Append diagnostics instead index the submitted
batch. Term indices are also zero-based. Unknown
predicates, invalid predicate kinds and capacity errors identify the relevant
cause. Symbol-capacity failures locate a contributing fact after canonical
symbol sorting; they do not necessarily identify the first offending fact in
input order. Diagnostics omit runtime symbol contents. `error.code` is the
native status and `error.hint` provides context; do not parse the message prose
as a stable machine-readable grammar.

## Limits and derived counts

`engine.limits` is an immutable `Limits` snapshot read from the loaded library
using `maelys_datalog_limit_get()`. It reports `max_symbols`,
`string_pool_bytes`, `max_predicates`, `max_rules`, `max_arity`,
`max_body_literals`, `max_depth`, `max_edb_facts`, `max_idb_facts`,
`max_facts_per_pred`, `max_string_bytes`, `input_edb_text_bytes`,
`max_policy_atoms` and `max_policy_atom_bytes` (UTF-8 bytes excluding NUL).
These are build capacities, not
current occupancy. The total input count limit applies **before deduplication**;
additional distinct-symbol, byte-pool and per-predicate bounds can reject a
smaller batch.

`ruleset.program_counts(policy_index=0)` returns immutable `ProgramCounts`:
`predicates` (compiled registry including unused declarations), `facts`
(compiled policy facts) and `rules` (normalized rules, including expanded OR
alternatives). This does not prepare a session. Use `session.capacities` for
effective E/D/S/T quotas and EDB/result accessors for runtime occupancy.

`result.derived_fact_count()` calls
`maelys_datalog_result_derived_fact_count()` without solving again. It counts
distinct derived IDB facts across all predicates, including non-queryable
intermediate predicates, and excludes runtime EDB and policy facts. Therefore
it need not equal the size of an enumeration of `allow`. Query permissions still
govern enumeration and membership checks. Calling it after closing the result
raises `RuntimeError`.

## Manifest loading and policy-local vocabulary

`engine.load_manifest(path, allow_test_only=False,
allow_undeclared_policy_atoms=False)` delegates to the native manifest loader:
source SHA verification, domain/query validation, and atomic rejection are not
reimplemented in Python. `path` accepts a string or `pathlib.Path`.
`ruleset.policy_count` reports the number of loaded policies. Select explicitly
with `ruleset.solve(edb, policy_index=1)` or `ruleset.prepare(policy_index=1)`;
indices are zero-based in the loaded set, not source-file indices.

The C facade names the three values together:

| C value | Python spelling | Permission |
| --- | --- | --- |
| `MAELYS_DATALOG_PUBLIC_ALLOW_NONE` (`0u`, permanently) | `engine.load_manifest(path)` | Neither optional permission |
| `MAELYS_DATALOG_PUBLIC_ALLOW_TEST_ONLY` | `allow_test_only=True` | Admit enabled `test_only` policies |
| `MAELYS_DATALOG_PUBLIC_ALLOW_UNDECLARED_POLICY_ATOMS` | `allow_undeclared_policy_atoms=True` | Admit policy-local undeclared constants |

The two bits are independent and combine with `|`; they are not ordered
strict/permissive modes. `ALLOW_NONE` is not a denial: `ALLOW_NONE | X` is `X`.
Python keeps the two boolean keywords, both defaulting to `False`, with no
numeric mask or `allow_none` option. Without the test-only permission, an enabled
`"mode": "test_only"` entry fails the whole load with `FORBIDDEN`, rather than
being skipped. Once admitted, it is evaluated normally; the engine neither
simulates evaluation nor detects a production environment. Disabled entries keep
the manifest's existing behavior. `allow_test_only` bypasses neither SHA-256
verification nor atom checks. Predicate, capability and capacity checks remain
active with either or both permissions. The public C facade rejects every
unknown flag bit with `INVALID_ARGUMENT`, also when combined with known bits,
and clears `out_policy` on failure. Older libraries must reject unknown future
bits rather than ignore them.

`atoms` belongs to the registered domain, not the manifest. It authorizes
symbolic constants in Datalog predicate arguments and creates no facts. An EDB
`blocked/1` can receive `edb.add_fact("blocked", ["mallory"])` without declaring
`"mallory"`, while a rule checks `not(blocked(User))`. Writing
`blocked("mallory").` in the source requires `POLICY_FACT` origin and an allowed
constant (unless the manifest explicitly permits a local constant). Writing
`blocked("mallory")` in a rule body requires the constant too, even when
`blocked/1` is EDB: the distinction is source text versus runtime input.

`Engine.load_inline_ruleset` uses `maelys_datalog_policy_load_inline()`, which
has no flags, checks Datalog domain constants without an override, and reads no
manifest `test_only` metadata. Some legacy/advanced inline C functions have a
reserved argument that must be zero; they are different signatures, not an
additional permission path in this facade.

The vocabulary opt-in is restricted to manifest loading. It admits ordinary
policy string constants into that policy's symbol table without changing the
registered domain. Inline loads remain closed. Distinct referenced policy atoms
are bounded by 256 entries and 63 UTF-8 bytes each (native pool limits may be
tighter). Standard filter patterns are not atoms: they are outside this count
and whitelist, with their separate 256-byte bound. The first filter argument,
if it is a literal constant, remains an ordinary policy atom.

## Prepared sessions, not incremental evaluation

```python
from maelys_datalog import Capability

# ruleset is already loaded; every iteration uses a complete input batch.
with ruleset.prepare(required_capabilities=Capability.EXPLAIN_FALSE) as session:
    for user in ("alice", "bob", "alice"):
        edb = ruleset.edb()
        edb.add_facts([("user", [user]), ("owns", [user, "doc.pdf"])])
        with session.solve(edb) as result:
            print(result.contains_fact("allow", [user, "doc.pdf"]))
```

`Session` reuses prepared native state, resetting runtime facts on every solve.
There is no delta insertion/deletion or reuse of previous derived facts. Close
the live result before another `session.solve()`; otherwise Python rejects the
call. A failed solve publishes no result and permits retry with a corrected
batch. `Session.close()` closes its live result first. `Ruleset.close()` and
`Engine.close()` cascade in result → session → policy order. Close is idempotent.
Ruleset, Session and SolveResult also support context managers.

Engine and all its handles are confined to the thread that created the Engine;
cross-thread use/close is rejected before entering C. Separate workers create
their own Engines; domain registration remains process-wide and serialized.
Use `with`/`close()` deterministically: GC finalizers only warn; they never free
native storage or release a result lease.

## Explanations and full diagnostics

### Structured explanations

```python
proof = result.explain_true_structured("allow", ["alice", "roadmap.pdf"])
why = result.explain_false_structured("allow", ["mallory", "roadmap.pdf"])
if why["status"] == "complete":
    kinds = [obstacle["kind"] for obstacle in why["obstacles"]]
```

The two methods return a detached snapshot from the reference backend.
The result must be open when called. The copy survives closure, a later solve
and changes to other copies. Existing text methods keep their original output.
Unknown query symbols raise `NOT_FOUND`. A kind outside a configured mask
raises `UNSUPPORTED`. A failed call yields no decision.

Both shapes use `schemaVersion` 1 and the same field names across languages.
Use `contains_fact` to test membership. In `why-true`, `found` reports whether
the engine derived the fact. An input or policy fact can be present and still
give `not-derived` with an empty list of steps. In `why-false`, `found` covers
all three origins. A present fact gives `not-applicable` and its `queryOrigin`.
Check `truncated` before interpreting steps or obstacles. A bounded search
can be incomplete.

| `kind` | `status` | Records |
|---|---|---|
| `why-true` | `complete`, `not-derived` or `truncated` | `steps` in native order, with `ruleId`, `fact` and `premises` |
| `why-false` | `complete`, `not-applicable` or `truncated` | `query`, `queryOrigin`, `summary`, `obstacles` and search counters |

A positive premise includes its `kind`, `bodyIndex`, `origin` and `parentStep`
(a zero-based index or `None`). It carries an `atom`, a comparison or a filter.
Aggregate premises also carry `projectedVariable` and `aggregateValue`.
An obstacle records `ruleId`, `depth`, `target`, `bindings`, `supports`, `bodyIndex`
and `origin`. Its `kind` selects a pattern with `unboundTermMask`, a comparison
(`op`, `lhs`, `rhs`) or a filter (`filterKind`, `filterProgramIndex`, `filterValue`).
Aggregate mismatches include `observed` and `expected`. A binding pairs
`variable` and `value`. A support records `bodyIndex`, `origin` and `fact`.
Origins are `edb`, `idb`, `policy-fact` or `None`. Rule IDs start at one.
Treat rule, step and variable identifiers as local to the snapshot.
The bindings do not expose program rules and a snapshot carries no policy
identity, so never persist these numbers or match them against another policy.

`filterKind` is the registered filter name, such as `starts_with`. Numeric
catalog slots depend on registration order. `filterProgramIndex` is the
zero-based index of the compiled filter in this program. Two uses of the
same name can have different patterns and indices. Keep this index local
to the snapshot too.

Negative explanations also carry `candidateRuleCount`, `substitutionCount`,
`filterCostUnits` and the `limitHits` bit mask (1 candidate rules, 2 substitutions,
4 depth, 8 diagnostics, 16 filter cost). `summary` is `no-candidate-rule` or
`None`. `not-applicable` means the fact was found.

Facts contain `predicate` and `terms`. Symbols are strings, booleans stay
booleans and integer terms use `int`. Unbound pattern terms have the shape
`{"variable": 0}`. The result is a dictionary with nested lists and dictionaries.

These records can reveal other principals, policy constants and intermediate
facts. Filter them before display or logging. Business reason codes and
localization belong to the application. The binding copies native views via
the SDK JSON v1 writers, which encode integers as `{"integer":"42"}`.
Both binding builds require `MAELYS_DATALOG_HAS_EXPLANATION_JSON_V1`.
Without a workspace the binding allocates one temporary arena and releases
the prepared handle on success and on failure. With a workspace, text and
structured calls share a single prepared explanation for the same typed
query, kind and result generation. Output conversion and copies allocate.

### Optional reusable workspace (0.5.0)

```python
from maelys_datalog import ExplanationKind

with ruleset.prepare(explanations=ExplanationKind.TRUE | ExplanationKind.FALSE) as session:
    with session.solve(edb) as result:
        print(result.explain_true("allow", ["alice", "roadmap.pdf"]))
        print(result.explain_false("allow", ["mallory", "roadmap.pdf"]))
```

No workspace is reserved by default. This option reserves one native allocation
at session creation, bounded by the maximum of the selected kinds' storage
bounds. Each `explain_*` then measures and writes through the native session
cache: one preparation, no new CFFI exploration arena and no reference-engine
allocator calls on either call. Python/CFFI still allocate argument conversions,
output buffers and strings. The old default already prepared once without native
engine allocation; the improvement is reusing its workspace, not removing a
second exploration from that old Python path.

The one-entry cache survives matching repeated calls and ordinary membership
queries; changing kind/predicate/typed values replaces it. A result close clears
it automatically, including after a text-allocation/write/decode exception.
Returned strings remain independent. Unselected kinds raise native `UNSUPPORTED`,
not an allocating fallback. Session confinement and explicit context management
are unchanged. `ruleset.solve(edb, explanations=...)` forwards the same option,
but only an explicitly reused session amortizes its creation across requests.

### Default prepared path

`result.explain_true(predicate, terms)` and `result.explain_false(predicate,
terms)` return the native UTF-8 document unchanged. Their public signatures
are unchanged. Without the opt-in, they do not call the legacy
direct-text function twice. Each call follows this sequence:

```text
live result
  → query workspace size/alignment
  → allocate aligned Python-owned storage
  → prepare ONE explanation (temporarily leases the result)
  → read cached text size → allocate text buffer → write text
  → copy UTF-8 text into a Python str
  → release explanation in finally → return independent str
```

The workspace and output buffer serve different purposes: the former retains
the bounded explanation, the latter receives its formatted text. Text size
excludes the terminating NUL; the binding reserves one extra byte. The workspace
owner stays alive through native release. If text sizing, allocation, writing or
decoding fails, `finally` still releases the handle, allowing the result to close
and its session to be reused. A failed preparation publishes no handle to release.

The reference backend does not allocate on this prepared native path. Python and
CFFI still allocate the workspace, conversion objects and returned string. There
is no cross-call explanation cache on this default path: two Python calls prepare two explanations.
Neither call reruns the solver. Native C callers can instead reuse their own
aligned arena and perform multiple writes from one prepared handle. Python keeps
that lower-level lifecycle internal, so existing callers need no extra `close()`.

Both documents start with `MAELYS-DATALOG-v2`, followed by `document=why-true`
or `document=why-false`. Dispatch readers on the second line; the first line
alone no longer means Why-true. Why-false keeps its statuses: `complete`,
`truncated`, or `not-applicable`. This replaces its historical
`MAELYS-DATALOG-WHY-FALSE-v1` header; there is no compatibility-output switch.
Python returns the native text and does not parse the old header. Why-true
output is unchanged and may also be truncated.
Truncated output is not proof of non-derivability. The reference bounds are 128
candidate rules, 4,096 substitutions per rule, depth 10 and 16 diagnostics;
filter work is bounded too. Limits are not caller-tunable. Text may contain
sensitive policy and input values; do not log it indiscriminately.

Unknown query symbols raise native `NOT_FOUND` for explanations (unlike the
membership query, which returns False); unsupported capabilities raise native
`UNSUPPORTED`. Errors must not be converted into a policy denial or fabricated
explanation. Standard `starts_with`, `ends_with`, `contains` are available in
policy source and participate in Why-true/Why-false. They are ground-only,
non-generative filters, not functions that bind previously unbound variables.

`MaelysDatalogError.status` and the retained alias `.code` carry the operation's
native status. `.diagnostic` is an immutable `Diagnostic` containing `source`,
`code`, `phase`, `line`, `column`, `message`, `hint`, and the independent
sections selected by `present` (predicate, capacity, depth and other details).
Its code is **not** the operation status. `Status` exposes all named native
operation statuses for comparisons. APIs without a diagnostic output leave that object empty.
The convenient `.message` and `.hint` remain available. Do not parse prose.

## Stratified count (0.6.0)

The reference backend supports `count(I, event(I,G,_), N)` in rule bodies,
with `G` bound by an ordinary positive atom. It counts distinct typed `I`
values and emits zero for an explicitly bound empty group. The usual typed
result enumeration and `explain_true` / `explain_false` methods work with counts.
`Capability.AGGREGATES` requests this contract explicitly; loading an aggregate
program already makes it required. This capability currently means stratified
count only. Unsupported backends fail before preparation.
Each `Session.solve()` still recomputes its input snapshot; it is not
a streaming update API. Python conversions and output strings still allocate.

## Identities, capabilities and work limits

- `ruleset.fingerprint`: identity of the loaded policy set.
- `session.fingerprint` / `result.fingerprint`: selected policy authority.
- `session.execution_fingerprint` / `result.execution_fingerprint`: additionally
  binds the backend identity, required capabilities, effective work budget and
  native size profile. It does not hash runtime facts or sign an attestation.

`prepare()` and convenience `solve()` accept `required_capabilities` (a
`Capability` bitmask) and `work_limit` (uint64; zero selects the native default
1,048,576 host work units). The backend is explicitly the built-in reference.
**That backend does not advertise WORK_LIMIT:** a nonzero `work_limit` or an
explicit requirement for WORK_LIMIT raises UNSUPPORTED at preparation. The
default must not be presented as an enforced solver deadline. Work accounting
in the extension SDK is cooperative, not a wall-clock deadline or sandbox.
Native rejection never silently selects another implementation.

## Raw result views

`result.enumerate_raw(predicate, arity)` returns tuples of immutable `ResultTerm`
objects. `kind` is `symbol`, `integer` or `boolean`; `value` is respectively a
result-local symbol ID, int64 or bool. Call `term.resolve()` or
`result.resolve_term(term)` while the owning result is open. Resolving against
another result or after closure fails. These views do not keep the native result
open after explicit closure. `enumerate_predicate_facts()` instead copies Python
values that remain usable after closure. Both enumerate derived IDB facts only
and preserve query permissions.

## Remaining boundaries

The following contracts apply to the single binding:

- Owner references are internal bookkeeping: `Ruleset._engine` and
  `Edb._ruleset`, `Session._ruleset`, `SolveResult._ruleset`. Do not read or
  replace them. The former unprefixed attributes have no compatibility aliases;
  this binding provides no public owner-navigation accessor. Constructor
  arguments named `engine` or `ruleset` retain their existing spelling.
- Garbage collection **never releases native resources**. `SolveResult`,
  `Session` and `Edb` emit `ResourceWarning` if collected unclosed; their
  destructors make no native calls. Enable these normally hidden warnings with
  `python -W always::ResourceWarning`. Owners retain their children, so merely
  deleting a result variable does not necessarily collect it or warn immediately.
  Close the result to release its session lease; close the owning Engine/Ruleset
  or use context managers to free the graph deterministically. An abandoned
  graph can retain native memory until process exit, even after the warning.
- Inputs are strings/int64/bools, never raw result IDs; no ruleset `intern_symbol`.
- EDB additions copy into opaque native storage and check the vocabulary when an
  append policy is selected. Solve checks the execution policy and its quotas.
- Native custom frontend/backend/planner/filter callbacks and program IR builders
  are separate extension-SDK APIs, not Python callback registrations here.
- True incremental inference is not provided by the current engine API.

## Numeric aggregates (0.7.0)

`min(V,event(_,G,V),N)`, `max(...)` and `sum(...)` use the same syntax and
scope as count. The separate capabilities are `Capability.MIN`, `.MAX`, `.SUM`;
`.AGGREGATES` still means count only. Numeric projections must be integers in
0..2147483647. Empty extrema produce no tuple; empty sums produce zero. Sum
adds once per distinct complete source fact, so different event IDs with equal
values each contribute. A matching non-integer or overflow rejects the solve
with `INVALID_FIELD`. These are snapshot operators; see the
[aggregate contract](../../docs/specifications/maelys-datalog-v2/aggregates.md).

### Structural policy reads

`rules.reads_predicate("seed", 1, policy_index=0)` returns whether the selected policy structurally reads a
registry name/arity pair. Positive and negated body atoms and aggregate sources
count; comparisons, filters, rule heads and compiled facts do not. Unknown
constructions conservatively read every registry pair; unknown pairs return
false. Reads are cached at load time and require no native session. The binding
still allocates conversion/transport storage. Closed rulesets and invalid policy
indices are errors.
