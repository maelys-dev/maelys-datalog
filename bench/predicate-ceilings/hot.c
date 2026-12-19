/* SPDX-License-Identifier: MPL-2.0 */
/* Native diagnostic only. No clocks in the instrumented region. */
#define _POSIX_C_SOURCE 200809L
#include <maelys/datalog_builders.h>
#include <maelys/datalog_resources.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef CONFIGURE_SMALL
#include "src/runtime/maelys_datalog_predicate_quotas_internal.h"
#endif
#ifdef MEASURE_IR
#include <valgrind/callgrind.h>
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static maelys_datalog_fact_t input[128];
static maelys_datalog_session_t *s;
static size_t n;
static int first;
static int cycle(void) {
    int found = 0;
    maelys_datalog_result_t *r = NULL;
    int rc = maelys_datalog_session_solve(s,input,n,&r,NULL);
    if (!rc) rc = maelys_datalog_result_query(r,"out",input[first].terms,1,&found);
    if (r) rc |= maelys_datalog_result_free(r);
    return rc || !found;
}
#ifndef MEASURE_IR
static uint64_t clock_ns(void) {
    struct timespec ts;
    CHECK(!clock_gettime(CLOCK_MONOTONIC,&ts));
    return (uint64_t)ts.tv_sec * 1000000000u + ts.tv_nsec;
}
#endif
int main(int argc, char **argv) {
    CHECK(argc == 4);
    int configured = atoi(argv[1]), order = atoi(argv[2]);
    n = (size_t)atoi(argv[3]);
    CHECK(n == 64 || n == 128);
    CHECK(order >= 0 && order < 4);
    const maelys_datalog_predicate_t pred[] = {MAELYS_DATALOG_EDB("seed",1), MAELYS_DATALOG_IDB_QUERY("out",1)};
    const maelys_datalog_domain_t d = {"quota_hot",pred,2,NULL,0};
    CHECK(!maelys_datalog_domain_register(&d));
    const char *source = "out(X):-seed(X).";
    maelys_datalog_policy_t *p;
    CHECK(!maelys_datalog_policy_load_inline(d.name,"hot",source,strlen(source),&p,NULL));
    maelys_datalog_session_config_t *c;
    CHECK(!maelys_datalog_session_config_create(&c));
#ifdef CONFIGURE_SMALL
    if (configured) {
        maelys_datalog_predicate_quota_v1_t q[] = {{"seed",1,128},{"out",1,128}};
        CHECK(!maelys_datalog_session_config_set_predicate_quotas_v1(c,q,2));
    }
#else
    CHECK(!configured);
#endif
    CHECK(!maelys_datalog_session_create_configured(p,0,c,&s));
    for (size_t i = 0; i < n; ++i) {
        size_t v = order == 0 ? i : order == 1 ? n-1-i : order == 2 ? i/2 :
            (i % 2 ? n-1-i/2 : i/2);
        input[i].predicate = "seed";
        input[i].arity = 1;
        input[i].terms[0].kind = MAELYS_DATALOG_VALUE_INTEGER;
        input[i].terms[0].as.integer = (int64_t)v;
        if (!v) first = (int)i;
    }
    maelys_datalog_result_t *r;
    CHECK(!maelys_datalog_session_solve(s,input,n,&r,NULL));
    size_t len;
    maelys_datalog_fact_view_t rows[128];
    CHECK(!maelys_datalog_result_enumerate(r,"out",1,rows,128,&len));
    CHECK(len == (order == 2 ? n/2 : n));
    for (size_t i = 0; i < len; ++i) CHECK(rows[i].terms[0].as.integer == (int64_t)i);
    CHECK(!maelys_datalog_result_free(r));
    CHECK(!cycle());
#ifdef MEASURE_IR
    CALLGRIND_START_INSTRUMENTATION;
    CALLGRIND_ZERO_STATS;
    int rc = cycle();
    CALLGRIND_DUMP_STATS;
    CALLGRIND_STOP_INSTRUMENTATION;
    CHECK(!rc);
#else
    for (int i = 0; i < 1000; ++i) {
        uint64_t a = clock_ns();
        int rc = cycle();
        uint64_t elapsed = clock_ns()-a;
        CHECK(!rc);
        printf("%llu\n",(unsigned long long)elapsed);
    }
#endif
    CHECK(!maelys_datalog_session_free(s));
    CHECK(!maelys_datalog_session_config_free(c));
    CHECK(!maelys_datalog_policy_free(p));
    return 0;
}
