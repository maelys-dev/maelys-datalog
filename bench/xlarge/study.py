# SPDX-License-Identifier: MPL-2.0
"""Offline oracle for bench/xlarge/probe.c. Only SMALL and LARGE are executed."""
import csv
import sys
from pathlib import Path

# Probe record layouts
#   build  E D P S pool buffer terms predicates pointers fact policy EDB offset
#   plan   form mode E D S pool align host backend why pad arena ext_backend ext_why total
#   case   form variant N width path raw used status phase code kind observed limit rows IDB
SIZES = (16, 17, 32, 33, 63, 64, 65, 200, 255, 256, 257, 1000, 2000, 10000)
WIDTHS = (0, 12, 32)
VARIANTS = ("equal", "swap", "absent", "separate", "multi", "duplicate", "reverse")
MODES = ("exact", "internal", "external", "raw", "derived", "symbols", "text", "root", "root_short")


def counts(n, variant="base"):
    """Mathematical cardinalities, independent of where evaluation stops."""
    high = n // 2
    low = n - high
    pairs = high * low
    helpers = 4
    allowed = int(variant not in ("equal", "swap", "absent", "separate", "demote"))
    if variant == "equal":
        pairs = 0
    elif variant in ("absent", "separate"):
        pairs = high * (low - 1)
        helpers = 2
    elif variant == "demote":
        pairs = (high - 1) * (low + 1)
    elif variant == "multi":
        # Source has both roles, including a strict comparison with itself.
        pairs = high * (low + 1)
        helpers = 6
    return allowed, pairs + allowed, allowed, helpers + allowed


def demand(n, width):
    symbols = n if width else 0
    text = symbols * (width + 1)
    names = sum(len(name) + 1 for name in ("role", "role_rank", "request"))
    return n + 3, symbols, text, text + names


def checked(value, bits):
    if not 0 <= value < 1 << bits:
        raise OverflowError(f"{value} exceeds unsigned {bits}-bit range")
    return value


def index(e, text, bits=64):
    """Model input_edb.c with a hypothetical widening of both slots and journal."""
    positions = checked(5 * e, bits)
    bound = checked(text + 1 + positions, bits)
    width = 2 if bound < 65536 else 4
    checked(bound, 8 * width)
    distinct = min(positions, text // 2 + text % 2)
    if distinct < 16:
        return bound, width, 0, 0
    slots = checked(1 << (2 * distinct - 1).bit_length(), bits)
    return bound, width, slots, checked((slots + distinct) * width + slots, bits)


def reserve(header, n, stride, text, metadata, bits):
    return checked(header + checked(n * stride, bits) + text + metadata, bits)


def expect(actual, wanted, context):
    if actual != wanted:
        raise ValueError(f"{context} expected {wanted}, got {actual}")


def refusal(form, n, width, variant, buffered, build):
    e, _, pred, symbols, _, buf = build[:6]
    raw, names, dictionary, text = demand(n, width)
    if raw > e:
        return "input", "MAX_EDB_FACTS", raw, e
    if buffered and text > buf:
        # role is interned first. Stop on the first string that will not fit.
        first = len("role") + 1
        failed = (buf - first) // (width + 1) + 1
        return "input", "INPUT_EDB_TEXT_BYTES", first + failed * (width + 1), buf
    if names > symbols:
        return "input", "MAX_SYMBOLS", symbols + 1, symbols
    if n > pred or (n == pred and variant == "duplicate"):
        return "input", "MAX_FACTS_PER_PRED", pred + 1, pred
    visible, hierarchy, _, _ = counts(n, variant)
    if form == "H" and hierarchy - visible > pred:
        return "solve", "MAX_FACTS_PER_PRED", pred + 1, pred
    quotas = {"raw": ("MAX_EDB_FACTS", raw), "symbols": ("MAX_SYMBOLS", names),
              "text": ("STRING_POOL_BYTES", dictionary),
              "root_short": ("STRING_POOL_BYTES", dictionary + 5)}
    if variant in quotas:
        kind, observed = quotas[variant]
        return "session_resources", kind, observed, observed - 1
    if variant == "derived":
        return "solve", "MAX_IDB_FACTS", 5, 4
    return None


def check_case(row, build):
    _, form, variant, size, length, path, raw, used, status, *result = row
    n, width = int(size), int(length)
    failure = refusal(form, n, width, variant, path != "direct", build)
    expected_raw, _, _, expected_text = demand(n, width)
    expected_raw += int(variant in ("multi", "duplicate", "early")) - int(variant == "absent")
    expect(int(raw), expected_raw, row)
    if path != "direct":
        rejected = failure and failure[1] in ("MAX_EDB_FACTS", "INPUT_EDB_TEXT_BYTES")
        expect(path, "append" if rejected else "buffer", row)
    expect(int(used), expected_text if path == "buffer" else 0, row)
    if failure:
        phase, kind, observed, cap = failure
        code = "solve_idb_overflow" if phase == "solve" else "operation_rejected"
        expect([status, *result], ["-12", phase, code, kind, str(observed), str(cap), "", ""], row)
    else:
        oracle = counts(n, variant)
        expect([status, *result], ["0", "", "", "", "", "", str(oracle[0]),
                                   str(oracle[1 + "HDS".index(form)])], row)
    return (form, variant, n, width, path != "direct"), bool(failure)


def scenarios(pred):
    for form in "HDS":
        for n in SIZES:
            for width in WIDTHS:
                for buffered in (False, True):
                    yield form, "base", n, width, buffered
        for variant in VARIANTS:
            yield form, variant, 8, 12, False
        for variant in ("before", "demote", "restore"):
            yield form, variant, 16 if form == "H" or pred == 64 else 200, 0, False
        if form != "H":
            for variant in ("duplicate", "early"):
                yield form, variant, pred, 0, False
    for variant in MODES:
        yield "S", variant, 16 if pred == 64 else 200, 32, False


def aligned(n, alignment):
    return (n + alignment - 1) // alignment * alignment


def session(inv, align, e, d, growth=0):
    """Fixed reference, shared heap policy without facts, no explanation workspace."""
    build_e = inv["capacity.input_facts"]
    stride = inv["sizeof.native_fact"]
    scratch = max(e * 4 * inv["pointer_bytes"], build_e * 2 * 2)
    prepared = inv["sizeof.inputs"] + growth + e * stride + scratch
    workspace = inv["sizeof.result"] + d * (stride + 2)
    header = inv["sizeof.session"]
    host = header + prepared + workspace
    arena = aligned(aligned(header, align) + prepared, align) + workspace
    return host, checked(arena, 8 * inv["pointer_bytes"])


def verify(out, profile):
    with (out / f"{profile}-inventory.csv").open() as f:
        inventory = dict(csv.reader(f))
    expect(inventory["profile"], profile, "inventory")
    inv = {k: int(v) for k, v in inventory.items() if v.isdecimal()}
    with (out / f"{profile}.csv").open() as f:
        rows = list(csv.reader(f))
    expect(rows[0][0], "build", profile)
    build = tuple(map(int, rows[0][1:]))
    e, _, pred, syms, pool, text, _, _, ptr, stride, policy, edb, header = build
    expected = (1024, 1024, 64) if profile == "SMALL" else (2048, 2048, 256)
    expect(build[:8], (*expected, 512, 32768, pool + 128 * 64, 4, 128), profile)
    keys = ("input_facts", "derived_facts", "facts_per_predicate", "symbols", "symbol_text_bytes")
    expect(tuple(inv["capacity." + k] for k in keys), build[:5], profile)
    expect((ptr, stride), (inv["pointer_bytes"], inv["sizeof.public_fact"]), profile)
    expect(inv["sizeof.symbols.index"], 2 * 2 * syms, profile)
    table = pool + syms * inv["stride.symbol_entry"] + 4 * syms + inv["symbols.metadata_and_padding"]
    expect(table, inv["sizeof.symbols"], profile)
    expect(inv["sizeof.edb.runtime_pair_ids_scratch"], 2 * e * 4, profile)
    bits = 8 * ptr
    metadata = index(e, text, bits)[3]
    expect(reserve(header, e, stride, text, metadata, bits), edb, profile)
    cases = []
    plans = {}
    retry = None
    failures = 0
    for row in rows[1:]:
        if row[0] == "plan":
            _, form, mode, *values = row
            (inp, derived, symbols, pool_bytes, alignment, host, backend, why,
             padding, arena, ext, external, total) = map(int, values)
            if mode == "default":
                requested = (e, build[1], syms, pool)
            else:
                n = 16 if pred == 64 else 200
                root = int(mode in ("root", "root_short"))
                requested = (n + 3 - (mode == "raw"), 5 - (mode == "derived"),
                             n + root - (mode == "symbols"),
                             n * 33 + root * 5 - (mode in ("root_short", "text")))
            expect((inp, derived, symbols, pool_bytes), requested, row)
            expect((bool(why), bool(external)), (mode == "internal", mode == "external"), row)
            model_host, base = session(inv, alignment, inp, derived)
            expect((host, backend, ext), (model_host, 0, 0), row)
            expect(arena, aligned(base, alignment) + why if why else base, row)
            expect((padding, total), (arena - host - why, arena + external), row)
            if (form, mode) in plans:
                raise ValueError(f"duplicate plan {form} {mode}")
            plans[form, mode] = (alignment, arena, why + external)
            continue
        expect(row[0], "case", row)
        key, rejected = check_case(row, build)
        if retry:
            expect(key, (retry, "absent", 4, 0, False), "reuse after failure")
        else:
            cases.append(key)
        retry = key[0] if rejected else None
        failures += int(rejected)
    expect(retry, None, "missing retry")
    required = list(scenarios(pred))
    expect(len(cases), len(required), profile)
    for i, item in enumerate(required):
        expect(cases[i], item, f"{profile} case {i}")
    expect(set(plans), {(f, "default") for f in "HDS"} | {("S", m) for m in MODES}, "plan coverage")
    expect(plans["S", "internal"][2], plans["S", "external"][2], profile)
    alignment, default, _ = plans["S", "default"]
    print(profile, "verified", len(cases), "cases,", failures, "refusals with recovery,",
          "policy", policy, "input", edb, "session", default, "exact", plans["S", "exact"][1],
          "optional explanation", plans["S", "internal"][2])
    return inv, build, alignment


def project(inv, build, alignment):
    # Keep the LARGE raw and derived pools. Only the predicate ceiling,
    # symbol dictionary (including its hash buckets) and input text grow.
    e, d, _, _, _, _, _, predicates, ptr, stride, policy, _, header = build
    bits = 8 * ptr
    for raw in (4914, 4915, 8192):
        bound, width, _, _ = index(raw, build[5], bits)
        print("index-only E", raw, "bound", bound, "entry bytes", width)
    print("model N per_pred symbols pool buffer bound width slots index_bytes policy edb session total")
    for n, pred in ((1000, 1024), (2000, 2048)):
        symbols = pred
        pool = 33 * symbols
        text = pool + predicates * 64
        bound, width, slots, metadata = index(e, text, bits)
        if n + 3 > e or not n <= pred <= e or symbols >= 65535:
            raise ValueError("candidate outside dense or workload limits")
        buckets = 1 << (2 * symbols - 1).bit_length()
        growth = (pool + symbols * inv["stride.symbol_entry"] + 2 * buckets
                  + inv["symbols.metadata_and_padding"] - inv["sizeof.symbols"])
        # Eight inline program slots in the policy set, one runtime dictionary.
        new_policy = checked(policy + 8 * growth, bits)
        buffer = reserve(header, e, stride, text, metadata, bits)
        arena = session(inv, alignment, e, d, growth)[1]
        print("model", n, pred, symbols, pool, text, bound, width, slots, metadata,
              new_policy, buffer, arena, checked(new_policy + buffer + arena, bits))
    print("theoretical N raw H D S symbols dictionary_text buffer_text (32-byte members)")
    for n in SIZES:
        raw, names, dictionary, text = demand(n, 32)
        print("theoretical", n, raw, *counts(n)[1:], names, dictionary, text)


if __name__ == "__main__":
    directory = Path(sys.argv[1])
    small = verify(directory, "SMALL")
    large = verify(directory, "LARGE")
    expect(small[1][8:11], large[1][8:11], "same target and policy representation")
    project(*large)
