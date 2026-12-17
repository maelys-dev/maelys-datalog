from pathlib import Path
import collections
import hashlib
import itertools
import json
import os
import subprocess
import sys

ROOT = Path(__file__).resolve().parent
sys.path.insert(0, str(ROOT / "harness"))
import python_perf as perf

metadata = json.loads((ROOT / "build-metadata.json").read_text())
roles = tuple(metadata["roles"])
cases = tuple(case for case in perf.CASES if case.startswith("93-"))
assert len(roles) == len(cases) == 4
samples_count, warmup = 501, 50
variants = tuple(itertools.chain.from_iterable((role, f"{role}_null") for role in roles))
passes = tuple(f"aa{i}" for i in range(4)) + ("ab0", "ab1")
pairs = tuple((candidate, roles[0]) for candidate in roles[1:]) + tuple(zip(roles[2:], roles[1:-1]))
raw = ROOT / "raw"
raw.mkdir()

def check_artifacts():
    for role, sha in metadata["roles"].items():
        dest = ROOT / "builds" / sha
        for filename, digest in metadata["builds"][role]["files"].items():
            assert perf.sha256(dest / filename) == digest, filename

def schedule(block):
    forward = variants if block == 1 else variants[::-1]
    order = cases if block == 1 else cases[::-1]
    for pass_name in passes:
        pass_variants = forward[::-1] if pass_name in ("aa1", "aa3", "ab1") else forward
        for case in order:
            for variant in pass_variants:
                yield pass_name, case, variant

def record(block):
    data = {label: {name: {} for name in passes} for label in variants}
    outputs = {}
    plan = list(schedule(block))
    for name, case, variant in plan:
        role = variant.removesuffix("_null")
        env = dict(os.environ, PYTHONPATH=metadata["builds"][role]["path"],
                   PYTHONHASHSEED="0", PYTHONDONTWRITEBYTECODE="1")
        env.pop("PYTHONHOME", None)
        raw_line = subprocess.check_output([
            sys.executable, "-B", str(ROOT / "harness/python_workload.py"), case,
            "--samples", str(samples_count), "--warmup", str(warmup), "--telemetry",
        ], cwd=ROOT, env=env, text=True)
        result = json.loads(raw_line)
        assert result["case"] == case and result["request_repetitions"] == 1
        perf.validate_telemetry(result, samples_count, warmup)
        assert result["output_sha256"] == outputs.setdefault(case, result["output_sha256"])
        (raw / f"{block}-{name}-{variant}-{case}.json").write_text(raw_line)
        for phase in perf.PHASES:
            data[variant][name][f"SMALL-default/{case}/{phase}"] = result["samples"][phase]
    return data, plan, outputs

def compare_block(data):
    comparisons = []
    for candidate, reference in pairs:
        screened = perf.screen_with_null(
            perf.compare(data, candidate, (reference,)),
            perf.compare(data, f"{reference}_null", (reference,)),
        )
        for row in screened:
            metric, key = row["metric"], row["scenario"]
            timings = {
                role: [perf.statistic(data[role][name][key], metric) / 1e3 for name in ("ab0", "ab1")]
                for role in (reference, candidate)
            }
            row.update(candidate=candidate, timings_us=timings,
                       delta_us=[a-b for a,b in zip(timings[candidate], timings[reference])])
        comparisons.extend(screened)
    null_rows = [dict(row, candidate=f"{role}_null") for role in roles
                 for row in perf.compare(data, f"{role}_null", (role,))]
    return comparisons, null_rows

check_artifacts()
result = dict(metadata, samples=samples_count, warmup=warmup, cases=cases, blocks=[],
              variants={variant: metadata["builds"][variant.removesuffix("_null")]["path"]
                        for variant in variants},
              script_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest())
for block in (1, 2):
    print(f"Block {block}, {len(variants)} independent labels, {len(cases)} cases", flush=True)
    data, plan, outputs = record(block)
    rows, null_rows = compare_block(data)
    result["blocks"].append(dict(block=block, plan=plan, outputs=outputs, rows=rows, null_rows=null_rows))
    (ROOT / "targeted-report.json").write_text(json.dumps(result, indent=2) + "\n")
    print(f"Block {block} finished, {len(rows)} comparisons", flush=True)
assert result["blocks"][0]["outputs"] == result["blocks"][1]["outputs"]
check_artifacts()
