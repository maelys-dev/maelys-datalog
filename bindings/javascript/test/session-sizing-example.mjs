/* SPDX-License-Identifier: MPL-2.0 */
import assert from 'node:assert/strict';

export async function sessionSizing({ Engine, Predicate, Status }, options = { profile: 'large' }) {
  const engine = await Engine.create(options);
  try {
    engine.registerDomain('sizing', [
      Predicate.edb('sample', 1), Predicate.edb('extra', 1),
      Predicate.idbQuery('selected', 1), Predicate.idb('other', 1),
    ]);
    const rules = engine.loadInlineRuleset(
      'sizing', 'demo', 'selected(X) :- sample(X). other(X) :- extra(X).');
    const ceiling = engine.limits.maxFactsPerPred;
    const inputFacts = ceiling + 1;
    const derivedFacts = ceiling;
    const session = rules.prepare({ capacities: { inputFacts, derivedFacts } });
    assert.equal(session.capacities.inputFacts, inputFacts);
    assert.equal(session.capacities.derivedFacts, derivedFacts);

    const input = rules.edb({ factCapacity: inputFacts + 1 });
    const append = (predicate, count) => {
      input.addFacts(Array.from({ length: count }, (_, i) => ({ predicate, terms: [BigInt(i)] })));
    };
    const expectCapacity = (name, limit, phase) => {
      assert.throws(() => session.solve(input), error => {
        assert.equal(error.status, Status.PAYLOAD_TOO_LARGE);
        assert.equal(error.diagnostic.phase, phase);
        assert.equal(error.diagnostic.capacity.name, name);
        assert.equal(error.diagnostic.capacity.limit, limit);
        assert.equal(error.diagnostic.capacity.observed, limit + 1);
        return true;
      });
      input.reset();
    };

    append('sample', ceiling + 1);
    expectCapacity('MAX_FACTS_PER_PRED', ceiling, 'input');

    append('sample', ceiling);
    append('extra', 2);
    expectCapacity('MAX_EDB_FACTS', inputFacts, 'session_resources');

    append('sample', ceiling);
    append('extra', 1);
    expectCapacity('MAX_IDB_FACTS', derivedFacts, 'solve');

    append('sample', ceiling);
    const result = session.solve(input);
    assert.equal(result.derivedFactCount(), ceiling);
    result.close();
  } finally {
    engine.close();
  }
}
