/* SPDX-License-Identifier: MPL-2.0 */
#include "src/core/maelys_datalog_solver.h"
#include <maelys/datalog.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int failures;
#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x);            \
            ++failures;                                                        \
        }                                                                      \
    } while (0)
#define INT(n) {.kind = MAELYS_DATALOG_VALUE_INTEGER, .as.integer = (n)}
static maelys_datalog_diagnostic_t load_error(const char *source) {
    maelys_datalog_policy_t *p = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_policy_load_inline("course_diag", "case", source,
                                               strlen(source), &p, &d);
    CHECK(rc == MAELYS_DATALOG_STATUS_INVALID_FIELD && !p);
    return d;
}
static void location(const char *source, const char *token, size_t line,
                     size_t column) {
    maelys_datalog_diagnostic_t d = load_error(source);
    CHECK(d.code == MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE);
    CHECK(!strcmp(d.token, token));
    CHECK(d.line == line && d.column == column);
    CHECK(strstr(d.message, token));
}
static void solve_error(const char *source, maelys_datalog_fact_t *facts,
                        size_t count, unsigned code) {
    maelys_datalog_policy_t *p = NULL;
    maelys_datalog_session_t *s = NULL;
    maelys_datalog_result_t *r = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_policy_load_inline("course_diag", "case", source,
                                               strlen(source), &p, &d);
    CHECK(!rc);
    if (rc)
        return;
    CHECK(!maelys_datalog_session_create(p, 0, &s));
    rc = maelys_datalog_session_solve(s, facts, count, &r, &d);
    CHECK(rc != 0 && !r);
    CHECK(d.code == code);
    if (code == MAELYS_DATALOG_DIAG_SOLVE_COMPARISON_TYPE_ERROR) {
        CHECK(!strcmp(d.message, "arithmetic overflow"));
        CHECK(strstr(d.hint, "overflow"));
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_COMPARISON);
    }
    if (code == MAELYS_DATALOG_DIAG_SOLVE_MAX_DEPTH) {
        CHECK(!strcmp(d.message, "evaluation exceeds derivation round limit"));
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_DEPTH);
        CHECK(d.limit_kind == MAELYS_DATALOG_LIMIT_MAX_DEPTH);
        CHECK(d.observed_count == d.depth && d.limit == d.depth_limit);
    }
    if (code == MAELYS_DATALOG_DIAG_SOLVE_IDB_OVERFLOW) {
        CHECK(!strcmp(d.message, "derived facts exceed capacity limit"));
        CHECK(d.hint[0]);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
    }
    if (s)
        CHECK(!maelys_datalog_session_free(s));
    if (p)
        CHECK(!maelys_datalog_policy_free(p));
}
int main(void) {
    maelys_datalog_predicate_t defs[24] = {MAELYS_DATALOG_EDB("edge", 2),
                                           MAELYS_DATALOG_EDB("request", 3),
                                           MAELYS_DATALOG_EDB("seed", 1),
                                           MAELYS_DATALOG_EDB("member", 2),
                                           MAELYS_DATALOG_EDB("group", 1),
                                           MAELYS_DATALOG_IDB_QUERY("allow", 3),
                                           MAELYS_DATALOG_IDB_QUERY("path", 2),
                                           MAELYS_DATALOG_IDB_QUERY("bad", 2),
                                           MAELYS_DATALOG_IDB_QUERY("out", 1)};
    char names[13][8];
    for (unsigned i = 0; i < 13; ++i) {
        snprintf(names[i], 8, "s%u", i + 1);
        defs[9 + i] = (maelys_datalog_predicate_t){
            names[i], 1,
            MAELYS_DATALOG_PREDICATE_IDB | MAELYS_DATALOG_PREDICATE_QUERY};
    }
    const maelys_datalog_domain_t domain = {"course_diag", defs, 22, NULL, 0};
    CHECK(!maelys_datalog_domain_register(&domain));
    location("allow(U, R, O) :- request(U, R, X).", "O", 1, 13);
    location("out(X) :- seed(X), A + 1 = B.", "A", 1, 20);
    location("out(X) :- seed(X),\n  X + Z * 2 = A.", "Z", 2, 7);
    location("out(X) :- seed(X), X + 1 = Missing.", "Missing", 1, 28);
    location("out(1) :- seed(Y)\n  or seed(X),\n  X > 0.", "X", 3, 3);
    location("out(1) :- seed(X)\n  or seed(Y),\n  X > 0.", "X", 3, 3);
    location("out(1) :- seed(LongName) or seed(Y),\n"
             "  seed(Z) or seed(LongName),\n"
             "  LongName > 0.", "LongName", 3, 3);
    location("bad(G, U) :- group(G), count(U, member(G, U), U).", "U", 1, 8);
    const char *missing = "bad(G, N) :- group(G), count(U, member(G, X), N).";
    location(missing, "U", 1, (size_t)(strchr(missing, 'U') - missing) + 1);
    location("bad(G, N) :- count(U, member(G, U), N).", "G", 1, 5);
    location("bad(G, U) :- group(G), count(U, member(G, U), N).", "U", 1, 8);
    maelys_datalog_diagnostic_t d = load_error("out(M) :- seed(N), M = N + 1.");
    CHECK(strstr(d.hint, "never bind"));
    d = load_error("out(U) :- seed(U), not(seed(_)).");
    CHECK(!strcmp(d.message, "anonymous variable is not allowed in not()"));
    CHECK(d.code ==
          MAELYS_DATALOG_DIAG_PARSER_ANONYMOUS_VARIABLE_IN_COMPARISON);
    d = load_error("out(U) :- seed(U), not(s1(U)).\ns1(U) :- out(U).\n");
    CHECK(d.code == MAELYS_DATALOG_DIAG_POLICY_NOT_STRATIFIABLE);
    CHECK(d.line == 1 && d.column == 1);
    CHECK(!strcmp(d.phase, "parser"));
    char strata[2048] = "";
    for (int i = 1; i <= 10; ++i) {
        char row[100];
        snprintf(row, sizeof(row), "s%d(X) :- seed(X), not(s%d(X)).\n", i,
                 i + 1);
        strcat(strata, row);
    }
    strcat(strata, "s11(X) :- seed(X).\n");
    d = load_error(strata);
    CHECK(d.code == MAELYS_DATALOG_DIAG_POLICY_NOT_STRATIFIABLE);
    CHECK(d.line == 1 && d.column == 1);
    CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
    CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_DEPTH);
    /* Neither an unrelated rule nor a positive edge imposes the extra stratum. */
    const char *prefixes[] = {"s1(X) :- seed(X).", "s1(X) :- s1(X).",
                              "out(X) :- s1(X)."};
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); ++i) {
        char multiple[4096];
        snprintf(multiple, sizeof(multiple), "%s\n%s", prefixes[i], strata);
        d = load_error(multiple);
        CHECK(d.code == MAELYS_DATALOG_DIAG_POLICY_NOT_STRATIFIABLE);
        CHECK(d.line == 2 && d.column == 1);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_PREDICATE);
        CHECK(!strcmp(d.predicate, "s1") && d.arity == 1);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_DEPTH);
        CHECK(d.limit_kind == MAELYS_DATALOG_LIMIT_MAX_STRATA);
        CHECK(d.observed_count == 11 && d.depth == d.observed_count);
    }
    char deep[2048] = "";
    for (int i = 13; i > 1; --i) {
        char row[80];
        snprintf(row, sizeof(row), "s%d(X) :- s%d(X).\n", i, i - 1);
        strcat(deep, row);
    }
    strcat(deep, "s1(X) :- seed(X).\n");
    maelys_datalog_fact_t one = {
        .predicate = "seed", .arity = 1, .terms = {INT(1)}};
    solve_error(deep, &one, 1, MAELYS_DATALOG_DIAG_SOLVE_MAX_DEPTH);
    maelys_datalog_fact_t input = {.predicate = "request",
                                   .arity = 3,
                                   .terms = {INT(1), INT(2), INT(1500)}};
    solve_error("allow(U,R,N) :- request(U,R,N), N*N*N*N*N*N*N*N > 0.", &input,
                1, MAELYS_DATALOG_DIAG_SOLVE_COMPARISON_TYPE_ERROR);
#ifndef MAELYS_DATALOG_PROFILE_LARGE
    maelys_datalog_fact_t edges[12];
    for (unsigned i = 0; i < 12; ++i)
        edges[i] = (maelys_datalog_fact_t){
            .predicate = "edge", .arity = 2, .terms = {INT(i), INT(i + 1)}};
    solve_error("path(U,V) :- edge(U,V). path(U,V) :- edge(U,W), path(W,V).",
                edges, 12, MAELYS_DATALOG_DIAG_SOLVE_IDB_OVERFLOW);
#endif
    for (int cat = MAELYS_DATALOG_SOLVE_DIAG_MAX_DEPTH;
         cat <= MAELYS_DATALOG_SOLVE_DIAG_SUM_OVERFLOW; ++cat) {
        maelys_datalog_internal_solve_diagnostic_t internal = {0};
        internal.category = (maelys_datalog_solve_diag_category_t)cat;
        internal.predicate_id = UINT16_MAX;
        internal.rule_id = UINT16_MAX;
        maelys_datalog_diagnostic_t out = MAELYS_DATALOG_DIAGNOSTIC_INIT;
        maelys_datalog_copy_solve_diagnostic(&out, &internal, NULL, NULL,
                                             MAELYS_ERR_INVALID_FIELD);
        CHECK(strcmp(out.message, maelys_datalog_solve_diagnostic_category_name(
                                      internal.category)));
        CHECK(out.hint[0]);
    }
    if (failures) {
        fprintf(stderr, "%d course diagnostic expectations failed\n", failures);
        return 1;
    }
    puts("course structured diagnostics PASS");
    return 0;
}
