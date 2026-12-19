"""Run the public session-sizing example against the loaded SDK."""

import subprocess
import sys
import unittest
from contextlib import closing
from pathlib import Path

from maelys_datalog import Engine, MaelysDatalogError, Predicate, SessionCapacities, Status


def session_sizing():
    with closing(Engine()) as engine:
        engine.register_domain("sizing", [
            Predicate.edb("sample", 1), Predicate.edb("extra", 1),
            Predicate.idb_query("selected", 1), Predicate.idb("other", 1),
        ])
        rules = engine.load_inline_ruleset(
            "sizing", "demo", "selected(X) :- sample(X). other(X) :- extra(X).")
        ceiling = engine.limits.max_facts_per_pred
        input_facts = ceiling + 1
        derived_facts = ceiling
        capacities = SessionCapacities(input_facts=input_facts, derived_facts=derived_facts)
        with rules.prepare(capacities=capacities) as session:
            assert session.capacities.input_facts == input_facts
            assert session.capacities.derived_facts == derived_facts

            with closing(rules.edb(fact_capacity=input_facts + 1)) as edb:
                def append(predicate, count):
                    edb.add_facts([(predicate, [i]) for i in range(count)])

                def expect_capacity(name, limit, phase):
                    try:
                        with session.solve(edb):
                            raise AssertionError("Expected a capacity failure")
                    except MaelysDatalogError as error:
                        assert error.status == Status.PAYLOAD_TOO_LARGE
                        assert error.diagnostic.phase == phase
                        assert error.diagnostic.limit_name == name
                        assert error.diagnostic.limit == limit
                        assert error.diagnostic.observed_count == limit + 1
                    edb.reset()

                append("sample", ceiling + 1)
                expect_capacity("MAX_FACTS_PER_PRED", ceiling, "input")

                append("sample", ceiling)
                append("extra", 2)
                expect_capacity("MAX_EDB_FACTS", input_facts, "session_resources")

                append("sample", ceiling)
                append("extra", 1)
                expect_capacity("MAX_IDB_FACTS", derived_facts, "solve")

                append("sample", ceiling)
                with session.solve(edb) as result:
                    assert result.derived_fact_count() == ceiling


class SessionSizingExampleTest(unittest.TestCase):
    def test_sizing(self):
        # The standalone program owns a fresh, bounded domain registry.
        subprocess.run([sys.executable, str(Path(__file__).resolve())], check=True)


if __name__ == "__main__":
    session_sizing()
