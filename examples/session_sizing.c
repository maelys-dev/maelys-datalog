/* SPDX-License-Identifier: MPL-2.0 */
#include <maelys/datalog.h>
#include <maelys/datalog_resources.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { fprintf(stderr, "Failed: %s\n", #condition); exit(EXIT_FAILURE); } \
} while (0)
#define OK(call) CHECK((call) == MAELYS_DATALOG_STATUS_OK)

static void append(maelys_datalog_input_edb_t *input, const char *predicate, size_t count) {
    for (size_t i = 0; i < count; ++i) {
        maelys_datalog_value_t value = {.kind = MAELYS_DATALOG_VALUE_INTEGER, .as.integer = (int64_t)i};
        OK(maelys_datalog_input_edb_add_fact(input, predicate, &value, 1, NULL));
    }
}

static void expect_capacity(maelys_datalog_session_t *session, maelys_datalog_input_edb_t *input,
                            maelys_datalog_limit_t kind, size_t limit, const char *phase) {
    maelys_datalog_diagnostic_t diag = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    maelys_datalog_result_t *result = NULL;
    CHECK(maelys_datalog_session_solve_edb(session, input, &result, &diag) ==
          MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    CHECK(result == NULL && (diag.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY));
    CHECK(diag.limit_kind == kind && diag.limit == limit && diag.observed_count == limit + 1);
    CHECK(strcmp(diag.phase, phase) == 0);
}

int main(void) {
    const maelys_datalog_predicate_t predicates[] = {
        MAELYS_DATALOG_EDB("sample", 1), MAELYS_DATALOG_EDB("extra", 1),
        MAELYS_DATALOG_IDB_QUERY("selected", 1), MAELYS_DATALOG_IDB("other", 1)
    };
    const maelys_datalog_domain_t domain = {"sizing", predicates, 4, NULL, 0};
    const char source[] = "selected(X) :- sample(X). other(X) :- extra(X).";
    OK(maelys_datalog_domain_register(&domain));
    maelys_datalog_policy_t *policy = NULL;
    OK(maelys_datalog_policy_load_inline(domain.name, "demo", source, strlen(source), &policy, NULL));

    size_t relation_limit, text_bytes;
    OK(maelys_datalog_limit_get(MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED, &relation_limit));
    OK(maelys_datalog_limit_get(MAELYS_DATALOG_LIMIT_INPUT_EDB_TEXT_BYTES, &text_bytes));
    maelys_datalog_session_config_t *config = NULL;
    OK(maelys_datalog_session_config_create(&config));
    maelys_datalog_session_resource_request_t request = MAELYS_DATALOG_RESOURCE_REQUEST_INIT;
    request.capacity_mask = MAELYS_DATALOG_CAPACITY_INPUT_FACTS | MAELYS_DATALOG_CAPACITY_DERIVED_FACTS;
    request.input_facts = relation_limit + 1;
    request.derived_facts = relation_limit;
    OK(maelys_datalog_session_config_set_resources(config, &request));

    maelys_datalog_session_storage_plan_t plan = MAELYS_DATALOG_SESSION_PLAN_INIT;
    OK(maelys_datalog_session_storage_requirements_configured(policy, 0, config, &plan, NULL));
    maelys_datalog_session_t *session = NULL;
    OK(maelys_datalog_session_create_configured(policy, 0, config, &session));
    maelys_datalog_session_resources_t effective = MAELYS_DATALOG_RESOURCES_INIT;
    OK(maelys_datalog_session_get_resources(session, &effective));
    CHECK(effective.input_facts == request.input_facts && effective.derived_facts == request.derived_facts);
    printf("Session arena %zu bytes, E/D %zu/%zu, per relation %zu\n",
           plan.arena_bytes, effective.input_facts, effective.derived_facts, relation_limit);

    maelys_datalog_input_edb_t *input = NULL;
    size_t input_capacity = effective.input_facts + 1;
    OK(maelys_datalog_input_edb_create_with_capacity(input_capacity, text_bytes, &input));

    append(input, "sample", relation_limit + 1);
    expect_capacity(session, input, MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED, relation_limit, "input");
    OK(maelys_datalog_input_edb_clear(input));

    append(input, "sample", relation_limit);
    append(input, "extra", 2);
    expect_capacity(session, input, MAELYS_DATALOG_LIMIT_MAX_EDB_FACTS, effective.input_facts, "session_resources");
    OK(maelys_datalog_input_edb_clear(input));

    append(input, "sample", relation_limit);
    append(input, "extra", 1);
    expect_capacity(session, input, MAELYS_DATALOG_LIMIT_MAX_IDB_FACTS, effective.derived_facts, "solve");
    OK(maelys_datalog_input_edb_clear(input));

    append(input, "sample", relation_limit);
    maelys_datalog_result_t *result = NULL;
    OK(maelys_datalog_session_solve_edb(session, input, &result, NULL));
    size_t derived;
    OK(maelys_datalog_result_derived_fact_count(result, &derived));
    CHECK(derived == relation_limit);
    OK(maelys_datalog_result_free(result));
    OK(maelys_datalog_input_edb_free(input));
    OK(maelys_datalog_session_free(session));
    OK(maelys_datalog_session_config_free(config));
    OK(maelys_datalog_policy_free(policy));
    return EXIT_SUCCESS;
}
