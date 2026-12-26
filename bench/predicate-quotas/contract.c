/* SPDX-License-Identifier: MPL-2.0 */
/* Executable examples for A2. Only program introspection comes from the SDK.
 * This local model has no engine hooks and implements no proposed SDK symbol. */
#include "../../docs/proposals/predicate-session-quotas.h"
#include <maelys/datalog_program.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef maelys_datalog_predicate_quota_v1_t quota;
typedef maelys_datalog_status_t status;
#define OK MAELYS_DATALOG_STATUS_OK
#define INVALID MAELYS_DATALOG_STATUS_INVALID_ARGUMENT
#define LARGE_REQUEST MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE
#define UNSUPPORTED MAELYS_DATALOG_STATUS_UNSUPPORTED
#define MISSING MAELYS_DATALOG_STATUS_NOT_FOUND

/* Fixture bounds, checked against the installed SDK below. */
enum { SLOTS = 128, NAME_BYTES = 64 };
typedef struct { char name[NAME_BYTES]; size_t arity, limit; } entry;
typedef struct { size_t count; entry items[SLOTS]; } request;
typedef struct { size_t limits[SLOTS]; } plan;

static status replace(request *r, const quota *q, size_t n, size_t ceiling) {
    if (!r || (n && !q)) return INVALID;
    if (n > SLOTS) return LARGE_REQUEST;
    request next = {0};
    for (size_t i = 0; i < n; ++i) {
        if (!q[i].name || !*q[i].name || q[i].arity > MAELYS_DATALOG_PUBLIC_MAX_TERMS)
            return INVALID;
        if (q[i].max_facts > ceiling || strlen(q[i].name) >= NAME_BYTES)
            return LARGE_REQUEST;
        for (size_t j = 0; j < i; ++j)
            if (q[i].arity == q[j].arity && !strcmp(q[i].name, q[j].name))
                return INVALID;
        strcpy(next.items[i].name, q[i].name);
        next.items[i].arity = q[i].arity;
        next.items[i].limit = q[i].max_facts;
    }
    next.count = n;
    *r = next;
    return OK;
}

static status index_of(const maelys_datalog_program_t *program, const char *name,
                       size_t arity, size_t *index) {
    maelys_datalog_program_info_t info;
    assert(maelys_datalog_program_info(program, &info) == OK);
    for (size_t i = 0; i < info.predicate_count; ++i) {
        maelys_datalog_predicate_t p;
        assert(maelys_datalog_program_predicate(program, i, &p) == OK);
        if (p.arity != arity || strcmp(p.name, name)) continue;
        if (!(p.flags & (MAELYS_DATALOG_PREDICATE_EDB | MAELYS_DATALOG_PREDICATE_IDB)))
            return MAELYS_DATALOG_STATUS_INVALID_FIELD;
        *index = i;
        return OK;
    }
    return MISSING;
}

/* This models only the extra gate. Other resource checks still apply. */
static status resolve(const maelys_datalog_program_t *program, const request *r,
                      int fixed_reference, plan *out) {
    if (r->count && !fixed_reference) return UNSUPPORTED;
    maelys_datalog_program_info_t info;
    assert(maelys_datalog_program_info(program, &info) == OK);
    assert(info.predicate_count <= SLOTS);
    plan next = {0};
    for (size_t i = 0; i < info.predicate_count; ++i)
        next.limits[i] = info.max_facts_per_predicate;
    for (size_t i = 0; i < r->count; ++i) {
        const entry *e = &r->items[i];
        size_t index;
        status s = index_of(program, e->name, e->arity, &index);
        if (s != OK) return s;
        next.limits[index] = e->limit;
    }
    *out = next;
    return OK;
}

int main(void) {
    const maelys_datalog_predicate_t preds[] = {
        {"seed", 1, MAELYS_DATALOG_PREDICATE_EDB},
        {"other", 1, MAELYS_DATALOG_PREDICATE_EDB},
        {"allow", 1, MAELYS_DATALOG_PREDICATE_IDB | MAELYS_DATALOG_PREDICATE_QUERY},
        {"fixed", 1, MAELYS_DATALOG_PREDICATE_POLICY_FACT}
    };
    const maelys_datalog_domain_t d = {"quota_model", preds, 4, NULL, 0};
    const char *source = "allow(X) :- seed(X). fixed(1).";
    maelys_datalog_policy_t *policy;
    maelys_datalog_session_t *session;
    const maelys_datalog_program_t *p;
    assert(maelys_datalog_domain_register(&d) == OK);
    assert(maelys_datalog_policy_load_inline(d.name, "test", source, strlen(source), &policy, NULL) == OK);
    assert(maelys_datalog_session_create(policy, 0, &session) == OK);
    assert(maelys_datalog_session_program(session, &p) == OK);
    size_t cap, slots, seed, other, allow;
    assert(maelys_datalog_limit_get(MAELYS_DATALOG_LIMIT_MAX_PREDICATES, &slots) == OK && slots == SLOTS);
    assert(maelys_datalog_limit_get(MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED, &cap) == OK);
    assert(index_of(p, "seed", 1, &seed) == OK);
    assert(index_of(p, "other", 1, &other) == OK);
    assert(index_of(p, "allow", 1, &allow) == OK);

    assert(cap == 64 || cap == 256);
    const size_t maximum = cap == 64 ? 128 : 256;
    request r = {0};
    plan base, first, second;
    assert(resolve(p, &r, 0, &base) == OK && base.limits[seed] == cap);
    char key[] = "seed";
    quota q[] = {{key, 1, 1}, {"allow", 1, 0}};
    assert(replace(&r, q, 2, maximum) == OK);
    key[0] = 'x';
    q[0].max_facts = cap;
    assert(resolve(p, &r, 1, &first) == OK);
    assert(first.limits[seed] == 1 && first.limits[allow] == 0 && first.limits[other] == cap);
    quota reversed[] = {{"allow", 1, 0}, {"seed", 1, 1}};
    assert(replace(&r, reversed, 2, maximum) == OK);
    assert(resolve(p, &r, 1, &second) == OK && !memcmp(&first, &second, sizeof(first)));
    assert(resolve(p, &r, 0, &second) == UNSUPPORTED);

    quota duplicate[] = {{"seed", 1, 2}, {"seed", 1, 3}};
    quota excess = {"seed", 1, maximum + 1};
    assert(replace(&r, duplicate, 2, maximum) == INVALID);
    assert(replace(&r, &excess, 1, maximum) == LARGE_REQUEST);
    assert(replace(&r, q, SIZE_MAX, maximum) == LARGE_REQUEST);
    assert(replace(&r, NULL, 1, maximum) == INVALID);
    assert(resolve(p, &r, 1, &second) == OK && !memcmp(&first, &second, sizeof(first)));
    quota bad[] = {{"seed", 1, 4}, {"unknown", 1, 1}};
    assert(replace(&r, bad, 2, maximum) == OK && resolve(p, &r, 1, &second) == MISSING);
    assert(!memcmp(&first, &second, sizeof(first)));
    bad[1].name = "other"; bad[1].arity = 2;
    assert(replace(&r, bad, 2, maximum) == OK && resolve(p, &r, 1, &second) == MISSING);
    bad[1].name = "fixed"; bad[1].arity = 1;
    assert(replace(&r, bad, 2, maximum) == OK);
    assert(resolve(p, &r, 1, &second) == MAELYS_DATALOG_STATUS_INVALID_FIELD);
    quota mixed[] = {{"seed", 1, maximum}, {"other", 1, 1}, {"allow", 1, maximum}};
    assert(replace(&r, mixed, 3, maximum) == OK);
    assert(resolve(p, &r, 0, &second) == UNSUPPORTED);
    assert(resolve(p, &r, 1, &second) == OK);
    assert(second.limits[seed] == maximum && second.limits[allow] == maximum);
    assert(second.limits[other] == 1 && base.limits[seed] == cap);
    assert(replace(&r, &excess, 1, maximum) == LARGE_REQUEST);
    assert(resolve(p, &r, 1, &second) == OK && second.limits[seed] == maximum);
    if (cap == 64) {
        quota raised = {"seed", 1, 65};
        assert(replace(&r, &raised, 1, maximum) == OK);
        assert(resolve(p, &r, 1, &second) == OK && second.limits[seed] == 65);
        assert(second.limits[other] == cap && second.limits[allow] == cap);
    }
    quota full = {"seed", 1, cap};
    assert(replace(&r, &full, 1, maximum) == OK && resolve(p, &r, 0, &second) == UNSUPPORTED);
    assert(resolve(p, &r, 1, &second) == OK && !memcmp(&base, &second, sizeof(base)));
    assert(replace(&r, NULL, 0, maximum) == OK && resolve(p, &r, 0, &second) == OK);
    assert(!memcmp(&base, &second, sizeof(base)) && first.limits[seed] == 1);
    assert(maelys_datalog_session_free(session) == OK);
    assert(maelys_datalog_policy_free(policy) == OK);
    printf("A2.1 admission model passed (default %zu, maximum %zu)\n", cap, maximum);
    return 0;
}
