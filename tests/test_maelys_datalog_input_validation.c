/* SPDX-License-Identifier: MPL-2.0 */
#include <maelys/datalog.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; \
} } while (0)

int main(void) {
    const maelys_datalog_predicate_t declarations[] = {
        MAELYS_DATALOG_EDB("seed", 1), {"fixed", 1, MAELYS_DATALOG_PREDICATE_POLICY_FACT},
        MAELYS_DATALOG_IDB_QUERY("out", 1),
    };
    const maelys_datalog_domain_t domain = {"input_validation", declarations, 3, NULL, 0};
    CHECK(maelys_datalog_domain_register(&domain) == MAELYS_DATALOG_STATUS_OK);
    const char *source = "fixed(1). out(X) :- seed(X).";
    maelys_datalog_policy_t *policy = NULL;
    CHECK(!maelys_datalog_policy_load_inline(domain.name, "p", source,
                                            strlen(source), &policy, NULL));
    maelys_datalog_session_t *session = NULL;
    CHECK(!maelys_datalog_session_create(policy, 0, &session));
    maelys_datalog_input_edb_t *edb = NULL;
    CHECK(!maelys_datalog_input_edb_create(&edb));
    maelys_datalog_fact_t facts[] = {
        {.predicate = "seed", .arity = 1,
         .terms = {{.kind = MAELYS_DATALOG_VALUE_INTEGER, .as.integer = 1}}},
        {.predicate = "seed", .arity = 1,
         .terms = {{.kind = MAELYS_DATALOG_VALUE_INTEGER, .as.integer = 2}}},
    };
    maelys_datalog_diagnostic_t early = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    maelys_datalog_diagnostic_t late = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    CHECK(!maelys_datalog_policy_validate_input_facts(policy, 0, NULL, 0, &early));
    CHECK(!maelys_datalog_policy_validate_input_facts(policy, 0, facts, 2, &early));
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 1, facts, 2, &early)
          == MAELYS_DATALOG_STATUS_NOT_FOUND);
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, NULL, 1, &early)
          == MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);

    /* Equal names may come from different caller buffers. A change to the
     * arity must still be detected at its first occurrence. */
    const char seed_a[] = "seed", seed_b[] = "seed";
    maelys_datalog_fact_t repeated[] = {facts[0], facts[0], facts[0], facts[0]};
    repeated[0].predicate = seed_a;
    repeated[1].predicate = seed_b;
    repeated[2].predicate = seed_b;
    repeated[2].arity = 0;
    repeated[3].predicate = NULL;
    CHECK(!maelys_datalog_policy_validate_input_facts(policy, 0, repeated, 2, &early));
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, repeated, 4, &early)
          == MAELYS_DATALOG_STATUS_INVALID_FIELD);
    CHECK(strstr(early.message, "Invalid fact at index 2: seed expects 1 arguments"));
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, repeated + 2, 2, &early)
          == MAELYS_DATALOG_STATUS_INVALID_FIELD);
    CHECK(strstr(early.message, "Invalid fact at index 0: seed expects 1 arguments"));
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, repeated + 3, 1, &early)
          == MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);

    const char *append_hint =
        "No facts were appended. Batch fact/term indices are zero-based; correct the batch and retry.";
    CHECK(!strcmp(early.hint, append_hint));
    repeated[3].predicate = seed_a;
    repeated[3].arity = MAELYS_DATALOG_PUBLIC_MAX_TERMS + 1u;
    CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, repeated + 3, 1, &early)
          == MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);
    CHECK(!strcmp(early.hint, append_hint));

    const struct {
        const char *predicate;
        size_t arity;
        maelys_datalog_status_t status;
        const char *message;
    } cases[] = {
        {"missing", 1, MAELYS_DATALOG_STATUS_INVALID_FIELD,
         "Invalid fact at index 1: unknown predicate missing/1."},
        {"seed", 0, MAELYS_DATALOG_STATUS_INVALID_FIELD,
         "Invalid fact at index 1: seed expects 1 arguments, received 0."},
        {"fixed", 1, MAELYS_DATALOG_STATUS_FORBIDDEN,
         "Invalid fact at index 1: fixed is a policy-fact predicate; runtime input is forbidden."},
        {"out", 1, MAELYS_DATALOG_STATUS_INVALID_FIELD,
         "Invalid fact at index 1: out is not an EDB predicate."},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        facts[1].predicate = cases[i].predicate;
        facts[1].arity = cases[i].arity;
        CHECK(maelys_datalog_policy_validate_input_facts(policy, 0, facts, 2, &early)
              == cases[i].status);
        CHECK(!strcmp(early.hint, append_hint));
        CHECK(!maelys_datalog_input_edb_add_facts(edb, facts, 2, NULL));
        maelys_datalog_result_t *result = NULL;
        CHECK(maelys_datalog_session_solve_edb(session, edb, &result, &late) == cases[i].status);
        CHECK(!result && early.status == late.status && early.code == late.code);
        CHECK(early.source == late.source && early.present == late.present);
        CHECK(!strcmp(early.phase, late.phase) && !strcmp(early.message, late.message));
        /* Pin the original solve payload independently of validation. Bytes
         * past each terminating NUL are unspecified by the diagnostic ABI. */
        CHECK(late.source == MAELYS_DATALOG_DIAGNOSTIC_SOLVE && late.present == 0);
        CHECK(late.code == MAELYS_DATALOG_DIAG_OPERATION_REJECTED && late.status == cases[i].status);
        CHECK(!strcmp(late.phase, "input") && !strcmp(late.message, cases[i].message));
        CHECK(!strcmp(late.hint, "Fact and term indices are zero-based. "
                                "Correct the batch and retry; no result was published."));
        size_t count = 0;
        CHECK(!maelys_datalog_input_edb_count(edb, &count) && count == 2);
        CHECK(!maelys_datalog_input_edb_clear(edb));
    }
    CHECK(!maelys_datalog_input_edb_free(edb));
    CHECK(!maelys_datalog_session_free(session));
    CHECK(!maelys_datalog_policy_free(policy));
    puts("validation and solve share messages with distinct hints; C append stays policy-independent");
    return 0;
}
