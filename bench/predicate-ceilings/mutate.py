#!/usr/bin/env python3
"""Link isolated, instrumented engine mutations against the guarded archive."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
FLAGS = ["-std=gnu11", "-I.", "-Iinclude", "-O1", "-g",
         "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
         "-fno-omit-frame-pointer"]
DRIVER = "bench/predicate-ceilings/contract.c"
MUTATIONS = [
    ("input-default", "core/edb.c", "edb->facts_per_pred[pid] >= MAELYS_DATALOG_RELATION_LIMIT(edb, pid)",
     "edb->facts_per_pred[pid] >= 64u"),
    ("input-off-by-one", "core/edb.c", "edb->facts_per_pred[pid] >= MAELYS_DATALOG_RELATION_LIMIT(edb, pid)",
     "edb->facts_per_pred[pid] > MAELYS_DATALOG_RELATION_LIMIT(edb, pid)"),
    ("derived-default", "core/solver.c", ">= MAELYS_DATALOG_RELATION_LIMIT(result, fact->predicate_id)",
     ">= 64u"),
    ("double-count", "core/solver.c",
     "if (solve_once_fact_in_range(result->idb_facts, result->idb_current_end, result->idb_merge_end, fact)) return 1;",
     "if (0) return 1;"),
    ("retained-default", "core/prepared_session.c",
     "const unsigned limit = MAELYS_DATALOG_RELATION_LIMIT(&s->edb, id);", "const unsigned limit = 64u;"),
    ("unrestricted-wrapper", "runtime/resources.inc", "if (!p->reference || c->transaction_solve",
     "if (!p->borrows || c->transaction_solve"),
    ("forget-identity", "runtime/resources.inc", "rc = quota_identity(s, identity, sizeof(identity));",
     "rc = 0;"),
    ("zero-inherits", "runtime/predicate_quotas.inc", "dest->by_id[id] = q->entries[i].limit;",
     "dest->by_id[id] = q->entries[i].limit ? q->entries[i].limit : 64;"),
    ("count-defaults", "runtime/predicate_quotas.inc", "if (limit == MAELYS_DATALOG_MAX_FACTS_PER_PRED) continue;",
     "if (limit == 255) continue;"),
    ("no-snapshot", "runtime/resources.inc", "rc = quota_resolve(rules, config->quotas, &s->inputs->edb.limits);",
     "rc = quota_resolve(rules, config->quotas, NULL);"),
]


def main():
    lib = Path(sys.argv[1]).resolve() / "libmaelys_allocation_guard.a"
    cc = [os.environ.get("CC", "cc"), *FLAGS]
    with tempfile.TemporaryDirectory() as directory:
        tmp = Path(directory)
        exe = tmp / "probe"
        command = [*cc, DRIVER, str(lib), "-o", str(exe)]
        subprocess.run(command, cwd=ROOT, check=True)
        subprocess.run([exe], check=True)
        survivors = []
        for label, suffix, old, new in MUTATIONS:
            layer, name = suffix.split("/")
            path = ROOT / "src" / layer / ("maelys_datalog_" + name)
            content = path.read_text()
            if old not in content:
                raise RuntimeError("mutation site missing: " + label)
            edited = tmp / path.name
            edited.write_text(content.replace(old, new, 1))
            if path.suffix == ".inc":
                unit = path.with_name("maelys_datalog_runtime.c")
                code = unit.read_text().replace(str(path.relative_to(ROOT)), str(edited))
                edited = tmp / unit.name
                edited.write_text(code)
            obj = tmp / "mutation.o"
            subprocess.run([*cc, "-include", "tests/fixtures/allocation_guard.h",
                            "-c", str(edited), "-o", str(obj)], cwd=ROOT, check=True)
            subprocess.run([*cc, DRIVER, str(obj), str(lib), "-o", str(exe)], cwd=ROOT, check=True)
            run = subprocess.run([exe], capture_output=True, text=True)
            if run.returncode == 0:
                survivors.append(label)
                print(label, "SURVIVED")
            elif run.returncode == 1 and "line " in run.stderr and "Sanitizer" not in run.stderr:
                print(label, "detected", run.stderr.strip().splitlines()[-1])
            else:
                raise RuntimeError(label + ": unexpected exit\n" + run.stderr)
        if survivors:
            raise SystemExit("survivors: " + ", ".join(survivors))


if __name__ == "__main__":
    main()
