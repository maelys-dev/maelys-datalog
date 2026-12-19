/* SPDX-License-Identifier: MPL-2.0 */
/* Diagnostic driver. See README for the temporary solver instrumentation. */
#include <maelys/datalog_builders.h>
#include <maelys/datalog_resources.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef CONFIGURE_SMALL
#include "src/runtime/maelys_datalog_predicate_quotas_internal.h"
#endif
#ifdef __EMSCRIPTEN__
#include <emscripten/stack.h>
#define READ_SP(v) ((v) = emscripten_stack_get_current())
#elif defined(__aarch64__)
#define READ_SP(v) __asm__ volatile("mov %0, sp" : "=r"(v))
#elif defined(__x86_64__)
#define READ_SP(v) __asm__ volatile("mov %%rsp, %0" : "=r"(v))
#else
#error Unsupported stack probe architecture
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"line %d: %s\n",__LINE__,#x); exit(1); } } while (0)
static uintptr_t start, peak;
static size_t hits;
void __attribute__((noinline)) quota_sample(void) {
    uintptr_t current;
    READ_SP(current);
    if (start && current < start) {
        ++hits;
        if (start-current > peak) peak = start-current;
    }
}
static maelys_datalog_fact_t rows[128];
int main(int argc, char **argv) {
    const int count = argc > 1 ? atoi(argv[1]) : 64;
    CHECK(count == 64 || count == 128);
    const maelys_datalog_predicate_t pred[] = {
        MAELYS_DATALOG_EDB("seed",1), MAELYS_DATALOG_IDB_QUERY("total",1),
        MAELYS_DATALOG_IDB_QUERY("least",1), MAELYS_DATALOG_IDB_QUERY("greatest",1),
        MAELYS_DATALOG_IDB_QUERY("number",1)
    };
    const maelys_datalog_domain_t domain = {"quota_stack",pred,5,NULL,0};
    const char *source = "total(N):-sum(X,seed(X),N). least(N):-min(X,seed(X),N). "
        "greatest(N):-max(X,seed(X),N). number(N):-count(X,seed(X),N).";
    CHECK(!maelys_datalog_domain_register(&domain));
    maelys_datalog_policy_t *p;
    CHECK(!maelys_datalog_policy_load_inline(domain.name,"sample",source,strlen(source),&p,NULL));
    maelys_datalog_session_config_t *c;
    CHECK(!maelys_datalog_session_config_create(&c));
#ifdef CONFIGURE_SMALL
    if (count == 128) {
        maelys_datalog_predicate_quota_v1_t q = {"seed",1,128};
        CHECK(!maelys_datalog_session_config_set_predicate_quotas_v1(c,&q,1));
    }
#endif
    maelys_datalog_session_storage_plan_t plan = MAELYS_DATALOG_SESSION_PLAN_INIT;
    CHECK(!maelys_datalog_session_storage_requirements_configured(p,0,c,&plan,NULL));
    maelys_datalog_session_t *s;
    CHECK(!maelys_datalog_session_create_configured(p,0,c,&s));
    char policy[65], identity[65];
    CHECK(!maelys_datalog_policy_fingerprint(p,policy));
    CHECK(!maelys_datalog_session_execution_fingerprint(s,identity));
    for (int i = 0; i < count; ++i) {
        rows[i].predicate = "seed";
        rows[i].arity = 1;
        rows[i].terms[0].kind = MAELYS_DATALOG_VALUE_INTEGER;
        rows[i].terms[0].as.integer = count - i;
    }
    maelys_datalog_result_t *r;
    READ_SP(start);
    CHECK(!maelys_datalog_session_solve(s,rows,count,&r,NULL));
    CHECK(hits >= 4);
    printf("%d arena=%zu solve=%zu hits=%zu ",count,plan.arena_bytes,(size_t)peak,hits);
    const char *queries[] = {"number","total","least","greatest"};
    for (size_t i = 0; i < 4; ++i) {
        static char text[4096];
        size_t required;
        maelys_datalog_value_t v = rows[0].terms[0];
        v.as.integer = 0;
        hits = peak = 0;
        READ_SP(start);
        CHECK(!maelys_datalog_result_explain_false_text(r,queries[i],&v,1,text,sizeof(text),&required));
        CHECK(hits);
        printf("%s=%zu ",queries[i],(size_t)peak);
    }
    printf("\n%s %s\n",policy,identity);
    CHECK(!maelys_datalog_result_free(r));
    CHECK(!maelys_datalog_session_free(s));
    CHECK(!maelys_datalog_session_config_free(c));
    CHECK(!maelys_datalog_policy_free(p));
    return 0;
}
