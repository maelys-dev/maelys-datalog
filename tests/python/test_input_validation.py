"""Vocabulary validation on an input EDB bound to one policy."""

from contextlib import closing
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
from unittest.mock import patch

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
                with pytest.raises(MaelysDatalogError) as repeated:
                    edb.add_fact(*bad)
                assert repeated.value.operation == "add_fact"
                assert repeated.value.diagnostic == single.value.diagnostic
                assert usage(edb) == before
                with pytest.raises(MaelysDatalogError) as batch:
                    edb.add_facts([("seed", ["discard"]), bad])
                for index, error in enumerate((single.value, batch.value)):
                    assert error.status == expected
                    assert error.operation == ("add_fact" if index == 0 else "add_facts")
                    assert error.diagnostic.phase == "input"
                    assert f"at index {index}:" in error.diagnostic.message
                    assert reason in error.diagnostic.message
                    assert error.hint.startswith("No facts were appended.")
                assert usage(edb) == before
            edb.add_fact("seed", ["retry"])
            with rules.solve(edb) as result:
                assert result.contains_fact("out", ["keep"])
                assert result.contains_fact("out", ["retry"])
                assert not result.contains_fact("out", ["discard"])


def single_fact_validation_reuses_only_successful_pairs():
    class ReadOnce(list):
        def __iter__(self):
            assert not getattr(self, "read", False), "caller terms were read twice"
            self.read = True
            return super().__iter__()

    class Alias(str):
        # A user-defined name must not match a different native spelling.
        def __hash__(self):
            return hash("seed")

        def __eq__(self, other):
            return True

    with Engine() as engine:
        engine.register_domain("single_input", [
            Predicate.edb("seed", 1), Predicate.edb("extra", 1), Predicate.idb_query("out", 1),
        ])
        with engine.load_inline_ruleset("single_input", "single", "out(X) :- seed(X).") as rules, \
                closing(rules.edb(fact_capacity=1)) as edb:
            with patch.object(edb, "_append", wraps=edb._append) as staged:
                edb.add_fact("seed", ReadOnce(["kept"]))
                assert staged.call_count == 1
                with rules.solve(edb) as result:
                    assert result.contains_fact("out", ["kept"])
                for empty in (edb.reset, edb.clear):
                    empty()
                    staged.reset_mock()
                    edb.add_fact("seed", [2])
                    staged.assert_not_called()
                    before = usage(edb)
                    for name in ("missing", Alias("missing")):
                        with pytest.raises(MaelysDatalogError, match="unknown predicate missing/1"):
                            edb.add_fact(name, [1])
                    for name in ("seed", "extra"):
                        with pytest.raises(TypeError, match="^Datalog terms must be str, int, or bool$"):
                            edb.add_fact(name, [None])
                        with pytest.raises(MaelysDatalogError) as full:
                            edb.add_fact(name, [3])
                        assert full.value.operation == "add_fact"
                        assert full.value.status == Status.PAYLOAD_TOO_LARGE
                        assert full.value.message == (
                            "Appending 1 entries to 1 exceeds input EDB capacity 1 (before deduplication).")
                    assert usage(edb) == before
                edb.clear()
                staged.reset_mock()
                edb.add_fact("extra", [4])
                staged.assert_called_once()  # Capacity failures did not populate the memo.

            # The native append has committed by the time the optional memo grows.
            edb.clear()
            with patch.object(edb, "_validated") as memo:
                memo.__contains__.return_value = False
                memo.add.side_effect = MemoryError
                edb.add_fact("seed", [5])
                memo.add.assert_called_once()
            assert len(edb) == 1

        # The first text failure must exercise validation even when other
        # EDBs have already used seed/1 on the previous ruleset.
        with engine.load_inline_ruleset("single_input", "small", "out(X) :- seed(X).") as rules, \
                closing(rules.edb(text_capacity=5)) as small:
            for warm in (False, True):
                if warm:
                    with closing(rules.edb()) as other:
                        other.add_fact("seed", [1])
                before = usage(small)
                with patch.object(small, "_append", wraps=small._append) as staged, \
                        pytest.raises(MaelysDatalogError) as overflow:
                    small.add_fact("seed", ["x"])
                assert staged.call_count == (0 if warm else 1)
                assert overflow.value.operation == "add_fact"
                assert overflow.value.message == (
                    "Fact 0, term 0: input EDB text capacity exhausted (including NUL terminators).")
                assert usage(small) == before


def shared_validation_stays_with_one_ruleset():
    with Engine() as engine:
        engine.register_domain("shared_input", [Predicate.edb("seed", 1), Predicate.idb_query("out", 1)])
        with engine.load_inline_ruleset("shared_input", "a", "out(X) :- seed(X).") as rules:
            with closing(rules.edb()) as first:
                first.add_fact("seed", ["old"])
            with closing(rules.edb(policy_index=0)) as second:
                with patch.object(second, "_append", wraps=second._append) as staged:
                    second.add_fact("seed", ["new"])
                    staged.assert_not_called()
                before = usage(second)
                for name, terms in (("missing", [1]), ("seed", [1, 2])):
                    for _ in range(2):
                        with pytest.raises(MaelysDatalogError, match="Invalid fact at index 0") as bad:
                            second.add_fact(name, terms)
                        assert bad.value.operation == "add_fact"
                        assert bad.value.status == Status.INVALID_FIELD
                        assert usage(second) == before
                with rules.solve(second) as result:
                    assert result.contains_fact("out", ["new"])
                    assert not result.contains_fact("out", ["old"])
            with engine.load_inline_ruleset("shared_input", "b", "out(X) :- seed(X).") as other, \
                    closing(other.edb()) as separate:
                with patch.object(separate, "_append", wraps=separate._append) as staged:
                    separate.add_fact("seed", [1])
                    staged.assert_called_once()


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
                closing(rules.edb(policy_index=0)) as first, closing(rules.edb(policy_index=1)) as selected:
            first.add_fact("first", [1])
            selected.add_fact("second", [42])
            for edb, other in ((first, "second"), (selected, "first")):
                before = usage(edb)
                with pytest.raises(MaelysDatalogError, match=f"unknown predicate {other}"):
                    edb.add_fact(other, [1])
                assert usage(edb) == before
            # A caller-supplied int subclass must not select another policy's
            # memo via equality or hide an invalid index via comparisons.
            class OtherIndex(int):
                def __eq__(self, other):
                    return True

                def __hash__(self):
                    return hash(0)

                def __lt__(self, other):
                    return True

                def __int__(self):
                    return 0

            with closing(rules.edb(policy_index=OtherIndex(1))) as alias:
                with pytest.raises(MaelysDatalogError, match="unknown predicate first/1"):
                    alias.add_fact("first", [1])
                alias.add_fact("second", [1])
            with pytest.raises(IndexError):
                rules.edb(policy_index=OtherIndex(2))
            with patch.object(rules, "_validated_inputs") as cache:
                with closing(rules.edb()) as unbound:
                    unbound.add_fact("first", [1])
                    unbound.add_fact("unknown", [1])
                    assert len(unbound) == 2
                assert not cache.mock_calls
            with patch.object(deferred, "_append", wraps=deferred._append) as staged:
                deferred.add_fact("unknown", [1])
                assert len(deferred) == 1
                staged.assert_not_called()
                deferred.clear()
            deferred.add_fact("second", [42])
            for edb in (deferred, selected):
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


@pytest.mark.parametrize("case", ["append", "single", "shared", "policy"])
def test_append_validation_in_isolated_registry(case, tmp_path):
    # The native domain registry is process-wide and has a fixed capacity.
    completed = subprocess.run([sys.executable, __file__, case, str(tmp_path)],
                               capture_output=True, text=True, check=False)
    assert completed.returncode == 0, completed.stdout + completed.stderr


if __name__ == "__main__":
    if sys.argv[1] == "append":
        bound_edb_rejects_invalid_append_atomically()
    elif sys.argv[1] == "single":
        single_fact_validation_reuses_only_successful_pairs()
    elif sys.argv[1] == "shared":
        shared_validation_stays_with_one_ruleset()
    else:
        early_validation_uses_selected_policy(Path(sys.argv[2]))
