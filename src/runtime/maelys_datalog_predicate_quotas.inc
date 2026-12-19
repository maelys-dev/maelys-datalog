/* SPDX-License-Identifier: MPL-2.0 */
#ifdef MAELYS_DATALOG_PROFILE_SMALL
/* Owned only by the config. Neither the session nor its plan borrows names. */
struct quota_request {
    size_t count;
    struct { char name[64]; uint8_t arity, limit; } entries[];
};

maelys_datalog_status_t maelys_datalog_session_config_set_predicate_quotas_v1(
    maelys_datalog_session_config_t *c,
    const maelys_datalog_predicate_quota_v1_t *entries, size_t count) {
    if (!c || (!entries && count)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (count > MAELYS_DATALOG_MAX_PREDICATES) return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
    struct quota_request *q = NULL;
    for (size_t i = 0; i < count; ++i) {
        const maelys_datalog_predicate_quota_v1_t *e = entries + i;
        if (!e->name || !*e->name || e->arity > MAELYS_DATALOG_MAX_ARITY)
            return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
        if (strlen(e->name) >= sizeof(q->entries[0].name) ||
            e->max_facts > MAELYS_DATALOG_SMALL_RELATION_MAX)
            return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
        for (size_t j = 0; j < i; ++j)
            if (entries[j].arity == e->arity && !strcmp(entries[j].name, e->name))
                return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    }
    if (count) {
        q = malloc(sizeof(*q) + count * sizeof(q->entries[0]));
        if (!q) return MAELYS_DATALOG_STATUS_INTERNAL;
        q->count = count;
        for (size_t i = 0; i < count; ++i) {
            strcpy(q->entries[i].name, entries[i].name);
            q->entries[i].arity = (uint8_t)entries[i].arity;
            q->entries[i].limit = (uint8_t)entries[i].max_facts;
        }
    }
    if (c->quotas) free(c->quotas);
    c->quotas = q;
    return MAELYS_DATALOG_STATUS_OK;
}

static maelys_datalog_status_t quota_key(const maelys_datalog_internal_ruleset_t *rules,
    const char *name, size_t arity, maelys_datalog_predicate_id_t *id) {
    if (!name || !*name || arity > MAELYS_DATALOG_MAX_ARITY)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_predicate_registry_find(&rules->registry, name, arity, id))
        return MAELYS_DATALOG_STATUS_NOT_FOUND;
    const maelys_datalog_predicate_entry_t *p =
        maelys_datalog_predicate_registry_get(&rules->registry, *id);
    if (!p || !(p->kind_flags & (MAELYS_DATALOG_PRED_KIND_EDB | MAELYS_DATALOG_PRED_KIND_IDB)))
        return MAELYS_DATALOG_STATUS_INVALID_FIELD;
    return MAELYS_DATALOG_STATUS_OK;
}

/* Plan checks every key before storage callbacks. Init resolves the same
 * immutable program indices into the already initialized default table. */
static maelys_datalog_status_t quota_resolve(const maelys_datalog_internal_ruleset_t *rules,
    const struct quota_request *q, maelys_datalog_relation_limits_t *dest) {
    for (size_t i = 0; i < q->count; ++i) {
        maelys_datalog_predicate_id_t id;
        maelys_datalog_status_t rc = quota_key(rules, q->entries[i].name, q->entries[i].arity, &id);
        if (rc) return rc;
        if (dest) dest->by_id[id] = q->entries[i].limit;
    }
    return MAELYS_DATALOG_STATUS_OK;
}

maelys_datalog_status_t maelys_datalog_session_predicate_quota_v1(
    const maelys_datalog_session_t *s, const char *name, size_t arity, size_t *out) {
    if (!s || !name || !out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!s->reference_backend) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    maelys_datalog_predicate_id_t id;
    maelys_datalog_status_t rc = quota_key(s->program.ruleset, name, arity, &id);
    if (!rc) *out = MAELYS_DATALOG_RELATION_LIMIT(&s->inputs->edb, id);
    return rc;
}

/* Canonical, fixed-width (index, ceiling) pairs in the existing scratch.
 * Zero is a real ceiling. Only inherited and explicit defaults are omitted. */
static maelys_datalog_status_t quota_identity(maelys_datalog_session_t *s,
    char *identity, size_t capacity) {
    _Static_assert(MAELYS_DATALOG_MAX_PREDICATES <= UINT8_MAX + 1u, "one-byte predicate index");
    int n = snprintf(identity, capacity, "maelys-execution-predicate-quotas-v1\n%s\n",
                     s->execution_fingerprint);
    if (n < 0 || (size_t)n >= capacity) return MAELYS_DATALOG_STATUS_INTERNAL;
    size_t used = (size_t)n;
    unsigned char *bytes = (unsigned char *)identity;
    for (size_t i = 0; i < MAELYS_DATALOG_MAX_PREDICATES; ++i) {
        unsigned limit = MAELYS_DATALOG_RELATION_LIMIT(&s->inputs->edb, i);
        if (limit == MAELYS_DATALOG_MAX_FACTS_PER_PRED) continue;
        if (capacity - used < 2) return MAELYS_DATALOG_STATUS_INTERNAL;
        bytes[used++] = (uint8_t)i;
        bytes[used++] = (uint8_t)limit;
    }
    if (used != (size_t)n && maelys_sha256_hex(bytes, used, s->execution_fingerprint))
        return MAELYS_DATALOG_STATUS_INTERNAL;
    return MAELYS_DATALOG_STATUS_OK;
}
#endif
