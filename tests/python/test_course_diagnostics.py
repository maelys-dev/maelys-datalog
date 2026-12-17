"""Course replay: structured input failures and fingerprint coverage."""
from contextlib import closing
import hashlib
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from maelys_datalog import Engine, Predicate, MaelysDatalogError, SessionCapacities
from maelys_datalog.engine import ffi, lib, _check


if __name__ == "__main__":
    class CourseDiagnosticsTest(unittest.TestCase):
        @classmethod
        def setUpClass(cls):
            cls.engine = Engine()
            cls.engine.register_domain("course_diag", [Predicate.edb("seed", 1),
                Predicate.idb_query("out", 1), Predicate.idb_query("hidden", 1)])

        @classmethod
        def tearDownClass(cls):
            cls.engine.close()

        def rules(self):
            return self.engine.load_inline_ruleset("course_diag", "course", "out(X):-seed(X).")

        def capacity(self, error, observed, limit, name):
            d = error.diagnostic
            self.assertEqual(error.status, -12)
            self.assertEqual((d.source, d.status, d.code, d.phase), (2, -12, 256, "input"))
            self.assertTrue(d.present & 4)
            self.assertEqual((d.observed_count, d.limit, d.limit_name), (observed, limit, name))
            self.assertEqual((error.message, error.hint), (d.message, d.hint))

        def test_text_bounds_and_atomic_reuse(self):
            with self.rules() as rules, closing(rules.edb()) as edb:
                with self.assertRaises(MaelysDatalogError) as caught:
                    edb.add_facts([("seed", [str(i).zfill(900)]) for i in range(self.engine.limits.input_edb_text_bytes // 901 + 1)])
                self.capacity(caught.exception, 5 + (self.engine.limits.input_edb_text_bytes // 901 + 1) * 901,
                              self.engine.limits.input_edb_text_bytes, "INPUT_EDB_TEXT_BYTES")
                self.assertEqual(len(edb), 0)
                edb.add_facts([("seed", ["ok"])])
                self.assertEqual(len(edb), 1)

        def test_single_symbol_bound(self):
            with self.rules() as rules, closing(rules.edb()) as edb:
                with self.assertRaises(MaelysDatalogError) as caught:
                    edb.add_facts([("seed", ["x" * 1025])])
                self.capacity(caught.exception, 1025, 1024, "MAX_STRING_BYTES")
                self.assertEqual(len(edb), 0)

        def test_raw_batch_bound_and_short_capacity(self):
            with self.rules() as rules:
                for capacity in (self.engine.limits.max_edb_facts, 2):
                    with closing(rules.edb(fact_capacity=capacity)) as edb:
                        with self.assertRaises(MaelysDatalogError) as caught:
                            edb.add_facts(("seed", [1]) for _ in range(capacity + 1))
                        self.capacity(caught.exception, capacity + 1, capacity, "MAX_EDB_FACTS")
                        self.assertEqual(caught.exception.operation, "add_facts")
                        self.assertEqual(len(edb), 0)
                        edb.add_facts([("seed", [1])])
                        self.assertEqual(len(edb), 1)

        def test_native_raw_bound(self):
            with self.rules() as rules, closing(rules.edb(fact_capacity=1)) as edb:
                facts = ffi.new("maelys_datalog_fact_t[2]")
                diagnostic = ffi.new("maelys_datalog_diagnostic_t *")
                lib.maelys_datalog_diagnostic_init(diagnostic, ffi.sizeof("maelys_datalog_diagnostic_t"))
                with self.assertRaises(MaelysDatalogError) as caught:
                    _check(lib.maelys_datalog_input_edb_add_facts(edb._edb, facts, 2, diagnostic), "append", diagnostic)
                self.capacity(caught.exception, 2, 1, "MAX_EDB_FACTS")

        def test_solve_forwarding_and_open_result_type(self):
            with self.rules() as rules, closing(rules.edb()) as edb:
                edb.add_facts([("seed", [1]), ("seed", [2])])
                with rules.prepare(capacities=SessionCapacities(derived_facts=1)) as session:
                    with self.assertRaises(MaelysDatalogError) as caught:
                        session.solve(edb)
                    d = caught.exception.diagnostic
                    self.assertEqual((caught.exception.message, caught.exception.hint), (d.message, d.hint))
                    self.assertTrue(d.present & 4)
                    # B changes the native wording independently; the binding must
                    # forward it verbatim, with no local solver-message mapping.
                with rules.prepare() as session, session.solve(edb) as result:
                    with self.assertRaises(RuntimeError) as caught:
                        session.solve(edb)
                    self.assertNotIsInstance(caught.exception, MaelysDatalogError)
                    self.assertIn("RuntimeError", type(session).solve.__doc__ or "")

        def test_unhashable_domain_name(self):
            class DomainName(str):
                __hash__ = None

            name = "course_unhashable"
            declaration = [Predicate.edb("seed", 1)]
            self.assertIsNone(self.engine.register_domain(DomainName(name), declaration))
            for spelling in (name, DomainName(name)):
                with self.assertRaises(MaelysDatalogError) as caught:
                    self.engine.register_domain(spelling, [Predicate.edb("seed", 2)])
                error = caught.exception
                self.assertEqual(error.status, -2)
                self.assertEqual(error.diagnostic.domain, name)
                self.assertIn("already registered with different content", error.message)
                self.assertTrue(error.hint)
            self.assertIsNone(self.engine.register_domain(name, declaration))

        def test_domain_conflict_ignores_str_subclass_repr(self):
            class DomainName(str):
                def __repr__(self):
                    raise AssertionError("domain conflict must not call the caller's repr")

            name = "course_repr_conflict"
            declaration = [Predicate.edb("seed", 1)]
            self.engine.register_domain(DomainName(name), declaration)
            with self.assertRaises(MaelysDatalogError) as caught:
                self.engine.register_domain(DomainName(name), [Predicate.edb("seed", 2)])
            error = caught.exception
            self.assertEqual(error.status, -2)
            self.assertEqual(error.operation, "register domain")
            self.assertEqual(error.diagnostic.phase, "register")
            self.assertIs(type(error.diagnostic.domain), str)
            self.assertEqual(error.diagnostic.domain, name)
            self.assertEqual(error.message, f"Domain {name!r} is already registered with different content")
            self.assertIsNone(self.engine.register_domain(DomainName(name), declaration))

        def test_domain_conflict(self):
            self.engine.register_domain("course_conflict", [Predicate.edb("seed", 1)])
            with self.assertRaises(MaelysDatalogError) as caught:
                self.engine.register_domain("course_conflict", [Predicate.edb("seed", 2)])
            self.assertEqual(caught.exception.status, -2)
            self.assertIn("already registered with different content", caught.exception.message)
            self.assertTrue(caught.exception.hint)
            # A malformed *new* domain must not be mislabeled a duplicate.
            with self.assertRaises(MaelysDatalogError) as malformed:
                self.engine.register_domain("course_invalid", [Predicate.edb("seed", 100)])
            self.assertNotIn("already registered", malformed.exception.message)

        def test_fingerprint_coverage(self):
            results = []
            for variant in ("base", "text", "whitelist", "domain"):
                child = subprocess.run([sys.executable, __file__, variant], capture_output=True, text=True)
                self.assertEqual(child.returncode, 0, child.stdout + child.stderr)
                results.append(json.loads(child.stdout))
            base, text, whitelist, domain = results
            self.assertTrue(all(a != b for a, b in zip(base, text)))
            self.assertNotEqual(base[0], whitelist[0])
            self.assertEqual(base[1], whitelist[1])
            self.assertNotEqual(base[2], whitelist[2])
            self.assertEqual(base[:2], domain[:2])
            self.assertNotEqual(base[2], domain[2])
            with self.rules() as rules:
                self.assertIn("whitelist", type(rules).fingerprint.__doc__ or "")

else:
    def test_course_replay_in_isolated_registry():
        child = subprocess.run([sys.executable, __file__], capture_output=True, text=True)
        assert child.returncode == 0, child.stdout + child.stderr


def fingerprint_variant(variant):
    with Engine() as engine, tempfile.TemporaryDirectory() as directory:
        predicates = [Predicate.edb("seed", 1), Predicate.idb_query("out", 1), Predicate.idb_query("hidden", 1)]
        if variant == "domain":
            predicates.append(Predicate.edb("unused", 1))
        engine.register_domain("course_fingerprint", predicates)
        source = "out(X):-seed(X). hidden(X):-seed(X)." + ("\n" if variant == "text" else "")
        path = Path(directory)
        (path / "rules.dl").write_text(source)
        queries = [dict(name="out", arity=1)]
        if variant == "whitelist":
            queries.append(dict(name="hidden", arity=1))
        document = dict(policy_set_id="course", policy_set_version="1", manifest_version="1",
            default_profile="enforce", created_for="test", strict_loading=True, fail_closed=True,
            capabilities=[], policies=[dict(policy_id="course", domain="course_fingerprint",
            file="rules.dl", sha256=hashlib.sha256(source.encode()).hexdigest(), mode="enforce",
            enabled=True, description="fingerprint coverage", queries=queries)])
        (path / "manifest.json").write_text(json.dumps(document))
        with engine.load_manifest(path / "manifest.json") as rules, closing(rules.edb()) as edb:
            edb.add_facts([("seed", [1])])
            with rules.prepare() as session, session.solve(edb) as result:
                print(json.dumps([rules.fingerprint, result.fingerprint, result.execution_fingerprint]))


if __name__ == "__main__":
    if len(sys.argv) == 2 and sys.argv[1] in ("base", "text", "whitelist", "domain"):
        fingerprint_variant(sys.argv[1])
    else:
        unittest.main()
