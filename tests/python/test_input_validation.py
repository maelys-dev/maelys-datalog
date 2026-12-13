"""Vocabulary validation on an input EDB bound to one policy."""

from contextlib import closing
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys

import pytest

from maelys_datalog import Engine, MaelysDatalogError, Predicate, Status
from maelys_datalog.engine import ffi, lib


def usage(edb):
    used, capacity = ffi.new("size_t *"), ffi.new("size_t *")
    assert lib.maelys_datalog_input_edb_text_usage(edb._edb, used, capacity) == 0
    return len(edb), int(used[0]), int(capacity[0])


def bound_edb_rejects_invalid_append_atomically():
    with Engine() as engine:
        engine.register_domain("early_input", [
            Predicate.edb("seed", 1), Predicate.policy_fact("fixed", 1),
            Predicate.idb_query("out", 1),
        ])
        with engine.load_inline_ruleset("early_input", "early",
                "fixed(1). out(X) :- seed(X).") as rules, closing(rules.edb()) as edb:
            edb.add_fact("seed", ["keep"])
            before = usage(edb)
            for bad, expected, reason in (
                (("missing", ["x"]), Status.INVALID_FIELD, "unknown predicate"),
                (("seed", ["x", "y"]), Status.INVALID_FIELD, "expects 1 arguments"),
                (("fixed", [1]), Status.FORBIDDEN, "policy-fact predicate"),
                (("out", [1]), Status.INVALID_FIELD, "not an EDB predicate"),
            ):
                with pytest.raises(MaelysDatalogError) as single:
                    edb.add_fact(*bad)
                with pytest.raises(MaelysDatalogError) as batch:
                    edb.add_facts([("seed", ["discard"]), bad])
                for index, error in enumerate((single.value, batch.value)):
                    assert error.status == expected
                    assert error.operation == ("add_fact" if index == 0 else "add_facts")
                    assert error.diagnostic.phase == "input"
                    assert f"at index {index}:" in error.diagnostic.message
                    assert reason in error.diagnostic.message
                assert usage(edb) == before
            edb.add_fact("seed", ["retry"])
            with rules.solve(edb) as result:
                assert result.contains_fact("out", ["keep"])
                assert result.contains_fact("out", ["retry"])
                assert not result.contains_fact("out", ["discard"])


def early_validation_uses_selected_policy(tmp_path):
    with Engine() as engine:
        policies = []
        for name in ("first", "second"):
            engine.register_domain("domain_" + name, [
                Predicate.edb(name, 1), Predicate.idb_query("out", 1),
            ])
            source = f"out(X) :- {name}(X)."
            path = tmp_path / f"{name}.dl"
            path.write_text(source)
            policies.append(dict(policy_id=name, domain="domain_" + name,
                file=path.name, sha256=sha256(source.encode()).hexdigest(), mode="enforce",
                enabled=True, description=name, queries=[dict(name="out", arity=1)]))
        manifest = tmp_path / "manifest.json"
        document = dict(policy_set_id="pair", policy_set_version="1", manifest_version="1",
            default_profile="enforce", created_for="test", strict_loading=True,
            fail_closed=True, capabilities=[], policies=policies)
        manifest.write_text(json.dumps(document))
        with engine.load_manifest(manifest) as rules, closing(rules.edb()) as deferred, \
                closing(rules.edb(policy_index=1)) as selected:
            with pytest.raises(MaelysDatalogError, match="unknown predicate first"):
                selected.add_fact("first", [1])
            for edb in (deferred, selected):
                edb.add_fact("second", [42])
                with pytest.raises(MaelysDatalogError, match="unknown predicate second"):
                    rules.solve(edb, policy_index=0)
                with rules.solve(edb, policy_index=1) as result:
                    assert result.contains_fact("out", [42])
            with pytest.raises(IndexError):
                rules.edb(policy_index=2)
        document["policies"] = []
        manifest.write_text(json.dumps(document))
        with engine.load_manifest(manifest) as rules, closing(rules.edb()) as edb:
            edb.add_fact("first", [1])
            assert len(edb) == 1
            with pytest.raises(IndexError):
                rules.edb(policy_index=0)


@pytest.mark.parametrize("case", ["append", "policy"])
def test_append_validation_in_isolated_registry(case, tmp_path):
    # The native domain registry is process-wide and has a fixed capacity.
    completed = subprocess.run([sys.executable, __file__, case, str(tmp_path)],
                               capture_output=True, text=True, check=False)
    assert completed.returncode == 0, completed.stdout + completed.stderr


if __name__ == "__main__":
    if sys.argv[1] == "append":
        bound_edb_rejects_invalid_append_atomically()
    else:
        early_validation_uses_selected_policy(Path(sys.argv[2]))
