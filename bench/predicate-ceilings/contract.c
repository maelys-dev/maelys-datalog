/* SPDX-License-Identifier: MPL-2.0 */
#include <maelys/datalog_backend.h>
#include <maelys/datalog_builders.h>
#include <maelys/datalog_window.h>
#include <maelys/datalog_inputs.h>
#include "src/runtime/maelys_datalog_predicate_quotas_internal.h"
#include "src/runtime/maelys_datalog_recycle_internal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(e) do { if (!(e)) { fprintf(stderr, "line %d: %s\n", __LINE__, #e); fflush(stderr); _Exit(1); } } while (0)
#define OK(e) do { int rc_ = (e); if (rc_) fprintf(stderr, "status %d\n", rc_); CHECK(rc_ == 0); } while (0)
#define BAD MAELYS_DATALOG_STATUS_INVALID_ARGUMENT
#define FULL MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE
#define NO MAELYS_DATALOG_STATUS_UNSUPPORTED
#define SET maelys_datalog_session_config_set_predicate_quotas_v1
#define GET maelys_datalog_session_predicate_quota_v1
#define LEN(a) (sizeof(a) / sizeof((a)[0]))
typedef maelys_datalog_session_t Session;
typedef maelys_datalog_session_config_t Config;
typedef maelys_datalog_predicate_quota_v1_t Limit;
typedef maelys_datalog_result_t Result;
typedef maelys_datalog_fact_t Fact;
typedef maelys_datalog_policy_t Policy;

static unsigned blocked, fail_next, allocations, frees;
void *maelys_test_malloc(size_t n) {
    CHECK(!blocked);
    if (fail_next) { fail_next = 0; return NULL; }
    ++allocations;
    return malloc(n);
}
void *maelys_test_calloc(size_t n, size_t w) { CHECK(!blocked); ++allocations; return calloc(n,w); }
void *maelys_test_realloc(void *p, size_t n) { CHECK(!blocked); ++allocations; return realloc(p,n); }
void maelys_test_free(void *p) { if (p) { CHECK(!blocked); ++frees; } free(p); }
void *maelys_test_memset(void *p, int v, size_t n) { return memset(p,v,n); }

static Fact facts[1025];
static Fact fact(const char *name, int x) {
    Fact f = {.predicate = name, .arity = 1};
    f.terms[0].kind = MAELYS_DATALOG_VALUE_INTEGER;
    f.terms[0].as.integer = x;
    return f;
}
static Policy *load(const char *name, const maelys_datalog_predicate_t *preds,
                    size_t count, const char *text) {
    maelys_datalog_domain_t d = {name, preds, count, NULL, 0};
    OK(maelys_datalog_domain_register(&d));
    Policy *p = NULL;
    maelys_datalog_diagnostic_t diag = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_policy_load_inline(name, name, text, strlen(text), &p, &diag);
    if (rc) fprintf(stderr, "%s %d %s\n", name, rc, diag.message);
    CHECK(!rc);
    return p;
}
static Config *config(const Limit *entries, size_t count) {
    Config *c;
    OK(maelys_datalog_session_config_create(&c));
    OK(SET(c, entries, count));
    return c;
}
static Session *create(Policy *p, Config *c) {
    Session *s;
    OK(maelys_datalog_session_create_configured(p, 0, c, &s));
    return s;
}
static Session *make_session(Policy *p, const Limit *limits, size_t n) {
    Config *c = config(limits, n);
    Session *s = create(p, c);
    OK(maelys_datalog_session_config_free(c));
    return s;
}
static size_t effective(Session *s, const char *name) {
    size_t n;
    OK(GET(s, name, 1, &n));
    return n;
}
static void same(Session *a, Session *b, int equal) {
    char x[65], y[65];
    OK(maelys_datalog_session_execution_fingerprint(a, x));
    OK(maelys_datalog_session_execution_fingerprint(b, y));
    CHECK((strcmp(x,y) == 0) == equal);
}
static Result *run(Session *s, size_t n) {
    Result *r = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_session_solve(s, facts, n, &r, &d);
    if (rc) fprintf(stderr, "%zu facts: %d %s\n", n, rc, d.message);
    CHECK(!rc && r);
    return r;
}
static void expect_count(Session *s, size_t n, size_t expected) {
    blocked = 1;
    Result *r = run(s,n);
    size_t count;
    OK(maelys_datalog_result_derived_fact_count(r,&count));
    CHECK(count == expected);
    OK(maelys_datalog_result_free(r));
    blocked = 0;
}
static void reject(Session *s, size_t n, int limit) {
    Result *r = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    blocked = 1;
    CHECK(maelys_datalog_session_solve(s, facts, n, &r, &d) == FULL && !r);
    if (limit >= 0) {
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
        CHECK(d.limit_kind == MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED);
        CHECK(d.limit == (size_t)limit && d.observed_count == d.limit + 1);
    }
    blocked = 0;
}
static void identities(Policy *p) {
    Session *plain = create(p,NULL);
    Config *c = config(NULL,0);
    Session *empty = create(p,c);
    same(plain,empty,1);
    OK(maelys_datalog_session_free(empty));
    Limit defaults[] = {{"seed",1,64},{"out",1,64}};
    OK(SET(c,defaults,2));
    Session *explicit = create(p,c);
    same(plain,explicit,1);
    OK(maelys_datalog_session_free(explicit));
    char name[] = "seed";
    Limit q[] = {{name,1,128},{"out",1,128}};
    OK(SET(c,q,2));
    name[0] = 'x';
    q[0].max_facts = 0;
    CHECK(SET(c,q,129) == FULL);
    CHECK(SET(c,NULL,1) == BAD);
    CHECK(SET(c,(Limit[]){{"seed",1,129}},1) == FULL);
    CHECK(SET(c,(Limit[]){{"seed",1,2},{"seed",1,0}},2) == BAD);
    fail_next = 1;
    CHECK(SET(c,defaults,2) == MAELYS_DATALOG_STATUS_INTERNAL && !fail_next);
    Session *wide = create(p,c);
    OK(SET(c,NULL,0));
    Session *cleared = create(p,c);
    same(plain,cleared,1);
    OK(maelys_datalog_session_free(cleared));
    OK(SET(c,(Limit[]){{"seed",2,1}},1));
    Session *bad = NULL;
    CHECK(maelys_datalog_session_create_configured(p,0,c,&bad) == MAELYS_DATALOG_STATUS_NOT_FOUND && !bad);
    OK(maelys_datalog_session_config_free(c));
    size_t n = 777;
    CHECK(GET(wide,"missing",1,&n) == MAELYS_DATALOG_STATUS_NOT_FOUND && n == 777);
    CHECK(effective(wide,"seed") == 128 && effective(plain,"seed") == 64);
    same(plain,wide,0);
    Session *other = make_session(p,(Limit[]){{"out",1,128},{"seed",1,128}},2);
    same(wide,other,1);
    OK(maelys_datalog_session_free(other));
    expect_count(plain,64,64);
    reject(plain,65,64);
    expect_count(wide,128,128);
    reject(wide,129,128);
    facts[128] = facts[0];
    reject(wide,129,128);
    facts[128] = fact("seed",129);
    expect_count(wide,128,128);
    reject(plain,65,64);
    OK(maelys_datalog_session_free(plain));
    OK(maelys_datalog_session_free(wide));
}
static void boundaries(Policy *p) {
    Limit q[] = {{"seed",1,128},{"out",1,7}};
    Session *s = make_session(p,q,2);
    expect_count(s,7,7);
    reject(s,8,7);
    expect_count(s,7,7);
    OK(maelys_datalog_session_free(s));
    q[0].max_facts = 0;
    s = make_session(p,q,1);
    CHECK(effective(s,"seed") == 0 && effective(s,"out") == 64);
    reject(s,1,0);
    expect_count(s,0,0);
    OK(maelys_datalog_session_free(s));
    q[0].max_facts = 128;
    q[1].max_facts = 128;
    Config *c = config(q,2);
    maelys_datalog_session_resource_request_t v = MAELYS_DATALOG_RESOURCE_REQUEST_INIT;
    v.capacity_mask = MAELYS_DATALOG_CAPACITY_INPUT_FACTS;
    v.input_facts = 96;
    OK(maelys_datalog_session_config_set_resources(c,&v));
    s = create(p,c);
    CHECK(effective(s,"seed") == 128);
    expect_count(s,96,96);
    reject(s,97,-1);
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_session_config_free(c));
    /* The extra tuple is derived from an independent, second EDB. */
    facts[128] = fact("extra",129);
    s = make_session(p,q,2);
    expect_count(s,128,128);
    reject(s,129,128);
    facts[128] = fact("extra",1);
    expect_count(s,129,128);
    facts[128] = fact("seed",129);
    OK(maelys_datalog_session_free(s));
}
static void aggregate(void) {
    static const maelys_datalog_predicate_t pred[] = {
        MAELYS_DATALOG_EDB("seed",1), MAELYS_DATALOG_IDB_QUERY("total",1),
        MAELYS_DATALOG_IDB_QUERY("least",1), MAELYS_DATALOG_IDB_QUERY("greatest",1),
        MAELYS_DATALOG_IDB_QUERY("number",1)
    };
    Policy *p = load("quota_agg",pred,LEN(pred),
        "total(N):-sum(X,seed(X),N). least(N):-min(X,seed(X),N). "
        "greatest(N):-max(X,seed(X),N). number(N):-count(X,seed(X),N).");
    Session *s = make_session(p,(Limit[]){{"seed",1,128}},1);
    Result *r = run(s,128);
    Fact expected[] = {fact("number",128),fact("least",1),fact("greatest",128),fact("total",8256)};
    for (size_t i = 0; i < LEN(expected); ++i) {
        int found;
        OK(maelys_datalog_result_query(r,expected[i].predicate,expected[i].terms,1,&found));
        CHECK(found);
    }
    Fact wrong = fact("number",127);
    char text[4096];
    size_t required;
    OK(maelys_datalog_result_explain_false_text(r,wrong.predicate,wrong.terms,1,text,sizeof(text),&required));
    CHECK(strstr(text,"128"));
    OK(maelys_datalog_result_free(r));
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_policy_free(p));
}

static unsigned callbacks;
static maelys_datalog_status_t spy(const maelys_datalog_program_t *p,
    const maelys_datalog_session_resources_t *r, size_t *n, size_t *a) {
    ++callbacks;
    return maelys_datalog_backend_reference_v6()->storage_requirements(p,r,n,a);
}
static void admission(Policy *p) {
    Config *c = config(NULL,0);
    maelys_datalog_session_storage_plan_t plan = MAELYS_DATALOG_SESSION_PLAN_INIT;
    OK(maelys_datalog_session_storage_requirements_configured(p,0,c,&plan,NULL));
    size_t bytes = plan.arena_bytes;
    void *storage = malloc(bytes);
    CHECK(storage);
    Limit q[] = {{"seed",1,128},{"out",1,128}};
    OK(SET(c,q,2));
    OK(maelys_datalog_session_storage_requirements_configured(p,0,c,&plan,NULL));
    CHECK(bytes == plan.arena_bytes);
    Session *s = NULL;
    blocked = 1;
    OK(maelys_datalog_session_init_configured(storage,bytes,p,0,c,&s,NULL));
    CHECK(effective(s,"seed") == 128);
    OK(maelys_datalog_session_free(s));
    blocked = 0;
    maelys_datalog_backend_v6_t wrapper = *maelys_datalog_backend_reference_v6();
    wrapper.storage_requirements = spy;
    OK(maelys_datalog_session_config_set_backend_v6(c,&wrapper));
    for (size_t i = 0; i < 3; ++i) {
        q[0].max_facts = 128 >> i;
        OK(SET(c,q,1));
        CHECK(maelys_datalog_session_storage_requirements_configured(p,0,c,&plan,NULL) == NO);
        CHECK(maelys_datalog_session_init_configured(storage,bytes,p,0,c,&s,NULL) == NO && !s);
        CHECK(maelys_datalog_session_create_configured(p,0,c,&s) == NO && !s);
        CHECK(callbacks == 0);
    }
    OK(SET(c,NULL,0));
    OK(maelys_datalog_session_storage_requirements_configured(p,0,c,&plan,NULL));
    CHECK(callbacks == 1);
    maelys_datalog_backend_t legacy = *maelys_datalog_backend_reference();
    OK(maelys_datalog_session_config_set_backend(c,&legacy));
    OK(SET(c,q,2));
    CHECK(maelys_datalog_session_create_configured(p,0,c,&s) == NO && !s);
    free(storage);
    OK(maelys_datalog_session_config_free(c));
    printf("arena=%zu, no provider callbacks on rejection\n",bytes);
}
static void transactions(Policy *p) {
    Limit q[] = {{"seed",1,128},{"out",1,128}};
    Session *s = make_session(p,q,2);
    maelys_datalog_input_options_t o = MAELYS_DATALOG_INPUT_OPTIONS_INIT;
    o.fact_capacity = 140;
    o.addition_capacity = o.removal_capacity = 4;
    size_t bytes, align;
    OK(maelys_datalog_session_inputs_storage_requirements(s,&o,&bytes,&align));
    void *store = malloc(bytes);
    CHECK(store);
    maelys_datalog_session_inputs_t *h;
    maelys_datalog_input_base_t before, after;
    Result *r;
    blocked = 1;
    OK(maelys_datalog_session_inputs_init(s,&o,store,bytes,&h));
    OK(maelys_datalog_session_inputs_base(h,&before));
    OK(maelys_datalog_session_inputs_replace(h,before,facts,128,&r,NULL));
    OK(maelys_datalog_result_free(r));
    OK(maelys_datalog_session_inputs_base(h,&before));
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    CHECK(maelys_datalog_session_inputs_apply(h,before,facts+128,1,NULL,0,&r,&d) == FULL && !r);
    CHECK(d.limit == 128 && d.observed_count == 129 && !strcmp(d.predicate,"seed"));
    Fact extra = fact("extra",129);
    CHECK(maelys_datalog_session_inputs_apply(h,before,&extra,1,NULL,0,&r,NULL) == FULL && !r);
    CHECK(maelys_datalog_session_inputs_replace(h,before,facts,129,&r,NULL) == FULL && !r);
    OK(maelys_datalog_session_inputs_base(h,&after));
    CHECK(before.generation == after.generation && before.incarnation == after.incarnation);
    OK(maelys_datalog_session_inputs_apply(h,before,facts+128,1,facts,1,&r,NULL));
    size_t n;
    OK(maelys_datalog_result_derived_fact_count(r,&n));
    CHECK(n == 128);
    int found;
    OK(maelys_datalog_result_query(r,"out",facts[0].terms,1,&found));
    CHECK(!found);
    OK(maelys_datalog_result_query(r,"out",facts[128].terms,1,&found));
    CHECK(found);
    OK(maelys_datalog_result_free(r));
    OK(maelys_datalog_session_inputs_free(h));
    blocked = 0;
    free(store);
    OK(maelys_datalog_session_free(s));
}
static void windows(Policy *p) {
    Limit q[] = {{"seed",1,128},{"out",1,128}};
    Session *a = make_session(p,q,2), *b = make_session(p,q,1);
    maelys_datalog_group_window_capacities_t caps = {3,140,140,128};
    size_t bytes, align;
    OK(maelys_datalog_group_window_storage_requirements(&caps,&bytes,&align));
    void *store = malloc(bytes);
    CHECK(store);
    maelys_datalog_group_window_t *w;
    CHECK(maelys_datalog_group_window_init(store,bytes,&caps,0,a,b,&w,NULL) == BAD && !w);
    OK(maelys_datalog_session_free(b));
    b = make_session(p,q,2);
    blocked = 1;
    OK(maelys_datalog_group_window_init(store,bytes,&caps,0,a,b,&w,NULL));
    OK(maelys_datalog_group_window_push(w,facts,128,NULL,NULL));
    Result *r, *same_result;
    OK(maelys_datalog_group_window_result(w,&r));
    CHECK(maelys_datalog_group_window_push(w,facts+128,1,NULL,NULL) == FULL);
    OK(maelys_datalog_group_window_result(w,&same_result));
    CHECK(same_result == r);
    maelys_datalog_group_window_usage_t u;
    OK(maelys_datalog_group_window_state(w,&u));
    CHECK(u.groups == 1 && u.unique_facts == 128 && u.next_group == 1);
    OK(maelys_datalog_group_window_push(w,facts,1,NULL,NULL));
    OK(maelys_datalog_group_window_free(w));
    blocked = 0;
    free(store);
    OK(maelys_datalog_session_free(a));
    OK(maelys_datalog_session_free(b));
}
static void recursion(void) {
    static const maelys_datalog_predicate_t pred[] = {
        MAELYS_DATALOG_EDB("edge",2), MAELYS_DATALOG_EDB("start",1),
        MAELYS_DATALOG_IDB_QUERY("path",1)
    };
    Policy *p = load("quota_path",pred,LEN(pred),
        "path(X):-start(X). path(Y):-path(X),edge(X,Y).");
    Limit q[] = {{"edge",2,128},{"path",1,128}};
    Session *s = make_session(p,q,2);
    /* Two recursive rounds, then a 129th distinct reachable vertex. */
    facts[0] = fact("start",1);
    for (int i = 1; i <= 128; ++i) {
        facts[i] = fact("edge",i == 1 ? 1 : 2);
        facts[i].arity = 2;
        facts[i].terms[1] = fact("start",i+1).terms[0];
    }
    expect_count(s,128,128);
    reject(s,129,128);
    expect_count(s,128,128);
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_policy_free(p));
}

static void shared(void) {
    /* Fill both pools independently. The ninth IDB tuple comes from a
     * second rule, so its failure needs no additional raw input. */
    static const char *const names[] = {"aa","ab","ac","ad","ae","af","ag","ah","ai",
                                         "ba","bb","bc","bd","be","bf","bg","bh","bi"};
    maelys_datalog_predicate_t pred[18];
    Limit q[18];
    char source[512] = "";
    for (int i = 0; i < 18; ++i) {
        pred[i] = (maelys_datalog_predicate_t){names[i],1,i < 9 ? MAELYS_DATALOG_PREDICATE_EDB :
            MAELYS_DATALOG_PREDICATE_IDB | MAELYS_DATALOG_PREDICATE_QUERY};
        q[i] = (Limit){names[i],1,128};
        if (i < 9) {
            for (int j = 0; j < (i == 8 ? 1 : 128); ++j)
                facts[128*i+j] = fact(names[i],j);
            size_t n = strlen(source);
            snprintf(source+n,sizeof(source)-n,"%s(X):-%s(X). ",names[i+9],names[i]);
        }
    }
    Policy *p = load("quota_full",pred,18,source);
    Session *s = make_session(p,q,18);
    expect_count(s,1024,1024);
    reject(s,1025,-1);
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_policy_free(p));
    strcat(source,"bi(1):-aa(0).");
    p = load("quota_derived",pred,18,source);
    s = make_session(p,q,18);
    reject(s,1024,-1);
    expect_count(s,1023,1024);
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_policy_free(p));
}

int main(void) {
    static const maelys_datalog_predicate_t pred[] = {
        MAELYS_DATALOG_EDB("seed",1), MAELYS_DATALOG_EDB("extra",1),
        MAELYS_DATALOG_IDB_QUERY("out",1)
    };
    Policy *p = load("quota_count",pred,LEN(pred),
        "out(X):-seed(X). out(X):-seed(X),X>0. out(X):-extra(X). out(X):-out(X).");
    for (int i = 0; i < 129; ++i) facts[i] = fact("seed",i+1);
    identities(p);
    boundaries(p);
    aggregate();
    admission(p);
    transactions(p);
    windows(p);
    recursion();
    shared();
    maelys_datalog_session_recycle_purge();
    OK(maelys_datalog_policy_free(p));
    CHECK(allocations == frees);
    printf("SMALL ceilings PASS, %u allocations, %u frees\n", allocations, frees);
    return 0;
}
