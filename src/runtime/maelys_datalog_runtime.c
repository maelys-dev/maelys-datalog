/* SPDX-License-Identifier: MPL-2.0 */
#include <maelys/datalog_explanations.h>
#include "src/public/maelys_datalog_public_internal.h"
#include "src/public/maelys_datalog_values_internal.h"
#include "src/runtime/maelys_datalog_transaction_internal.h"
#include "src/runtime/maelys_datalog_result_internal.h"
#include "src/runtime/maelys_datalog_recycle_internal.h"
#include "src/compiler/maelys_datalog_program_internal.h"
#include "src/core/maelys_datalog_prepared_session_internal.h"
#include "src/core/maelys_datalog_solver_internal.h"
#include "src/core/maelys_datalog_filter.h"
#include "src/core/maelys_datalog_query_internal.h"
#include "common/maelys_sha256.h"
#include "maelys/datalog_resources.h"
#include "maelys/datalog_inputs.h"
#include "maelys/datalog_backend.h"
#include <stdlib.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdatomic.h>

struct maelys_datalog_session_config {
    uint64_t required_capabilities;
    uint64_t work_limit;
    unsigned explanation_kinds;
    void *explanation_storage;
    size_t explanation_bytes;
    maelys_datalog_backend_t backend;
    char backend_name[64], backend_semantic_id[128];
    int custom_backend;
    maelys_datalog_backend_v6_t backend_v6;
    maelys_datalog_backend_transaction_solve_t transaction_solve;
    int use_v6;
    int canonical_reference;
    maelys_datalog_session_resource_request_t resources;
    size_t execution_byte_cap;
    maelys_datalog_caller_allocator_t allocator;
    maelys_datalog_context_t *context;
    char context_backend_name[64];
    maelys_datalog_backend_storage_t backend_storage;
};

static maelys_datalog_status_t create_resourced(
    const maelys_datalog_policy_t *, size_t, const maelys_datalog_session_config_t *,
    maelys_datalog_session_t **);
static void resource_session_unlink(maelys_datalog_session_t *);
static void resource_session_track_legacy(maelys_datalog_session_t *, size_t,
    const maelys_datalog_backend_storage_t *);
static void diagnostic_capacity(maelys_datalog_diagnostic_t *diagnostic,
    maelys_datalog_limit_t kind, size_t count, size_t limit) {
    if (!diagnostic) return;
    diagnostic->present |= MAELYS_DATALOG_DIAGNOSTIC_CAPACITY;
    diagnostic->observed_count = count;
    diagnostic->limit = limit;
    diagnostic->limit_kind = kind;
}
static maelys_datalog_status_t resource_failure(maelys_datalog_diagnostic_t *,
    maelys_datalog_status_t, const char *, size_t, size_t);

static maelys_datalog_status_t configure_explanation_workspace(
    maelys_datalog_session_t *, const maelys_datalog_session_config_t *);
static void destroy_explanation_workspace(maelys_datalog_session_t *);
static maelys_datalog_status_t session_create_with_storage(
    const maelys_datalog_policy_t *, size_t, const maelys_datalog_session_options_t *,
    const maelys_datalog_backend_storage_t *, maelys_datalog_session_t **);
static maelys_datalog_status_t context_session_create_with_storage(
    maelys_datalog_context_t *, const maelys_datalog_policy_t *, size_t, const char *,
    uint64_t, uint64_t, const maelys_datalog_backend_storage_t *, maelys_datalog_session_t **);

maelys_datalog_status_t maelys_datalog_session_config_create(
    maelys_datalog_session_config_t **out) {
    if (!out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    *out = calloc(1u, sizeof(**out));
    return *out ? MAELYS_DATALOG_STATUS_OK : MAELYS_DATALOG_STATUS_INTERNAL;
}
maelys_datalog_status_t maelys_datalog_session_config_set_required_capabilities(
    maelys_datalog_session_config_t *config, uint64_t capabilities) {
    if (!config || (capabilities & ~MAELYS_DATALOG_CAP_ALL))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    config->required_capabilities = capabilities;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_get_required_capabilities(
    const maelys_datalog_session_config_t *config, uint64_t *out) {
    if (!config || !out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    *out = config->required_capabilities;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_set_work_limit(
    maelys_datalog_session_config_t *config, uint64_t work_limit) {
    if (!config) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    config->work_limit = work_limit;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_get_work_limit(
    const maelys_datalog_session_config_t *config, uint64_t *out) {
    if (!config || !out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    *out = config->work_limit;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_free(
    maelys_datalog_session_config_t *config) {
    if (config) maelys_datalog_context_release(config->context);
    free(config);
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_set_explanation_workspace(
    maelys_datalog_session_config_t *config, unsigned kinds) {
    if (!config || (kinds & ~(unsigned)(MAELYS_DATALOG_EXPLAIN_TRUE | MAELYS_DATALOG_EXPLAIN_FALSE)))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    config->explanation_kinds = kinds;
    config->explanation_storage = NULL;
    config->explanation_bytes = 0;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_set_explanation_storage(
    maelys_datalog_session_config_t *config, unsigned kinds, void *storage, size_t bytes) {
    if (!config || !kinds ||
        (kinds & ~(unsigned)(MAELYS_DATALOG_EXPLAIN_TRUE | MAELYS_DATALOG_EXPLAIN_FALSE)) ||
        !storage || (uintptr_t)storage % _Alignof(max_align_t) ||
        bytes > UINTPTR_MAX - (uintptr_t)storage)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    config->explanation_kinds = kinds;
    config->explanation_storage = storage;
    config->explanation_bytes = bytes;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_create_configured(
    const maelys_datalog_policy_t *policy, size_t index,
    const maelys_datalog_session_config_t *config, maelys_datalog_session_t **out) {
    if (out) *out = NULL;
    if (!config) return maelys_datalog_session_create(policy, index, out);
    if (config->use_v6 || config->resources.struct_size)
        return create_resourced(policy, index, config, out);
    const maelys_datalog_session_options_t options = {
        .abi_version = MAELYS_DATALOG_BACKEND_ABI_VERSION,
        .struct_size = sizeof(options),
        .backend = config->custom_backend ? (config->canonical_reference
            ? maelys_datalog_backend_reference() : &config->backend) : NULL,
        .required_capabilities = config->required_capabilities,
        .work_limit = config->work_limit,
    };
    const maelys_datalog_backend_storage_t *storage = config->backend_storage.struct_size
        ? &config->backend_storage : NULL;
    maelys_datalog_status_t rc = config->context
        ? context_session_create_with_storage(config->context, policy, index,
            config->context_backend_name[0] ? config->context_backend_name : NULL,
            config->required_capabilities, config->work_limit, storage, out)
        : session_create_with_storage(policy, index, &options, storage, out);
    if (!rc) {
        rc = configure_explanation_workspace(*out, config);
        if (rc) {
            (void)maelys_datalog_session_free(*out);
            *out = NULL;
        }
    }
    return rc;
}

struct maelys_datalog_result {
    maelys_datalog_session_t *owner;
    void *state;
    maelys_datalog_prepared_explanation_t *explanations;
    maelys_datalog_fact_set_t derived;
    size_t per_predicate[MAELYS_DATALOG_MAX_PREDICATES];
};
struct backend_payload {
    maelys_datalog_fact_t canonical[MAELYS_DATALOG_MAX_EDB_FACTS];
    maelys_datalog_internal_fact_t derived[MAELYS_DATALOG_MAX_IDB_FACTS];
};
struct maelys_datalog_session {
    maelys_datalog_internal_prepared_session_t *inputs;
    maelys_datalog_program_t program;
    maelys_datalog_backend_t backend;
    char name[64], semantic_id[128], execution_fingerprint[65];
    void *state;
    maelys_datalog_session_resources_t resources;
    maelys_datalog_fact_t *canonical;
    maelys_datalog_internal_fact_t *emitted;
    int planned, owns_arena;
    size_t arena_bytes, backend_bytes;
    void *backend_bytes_start;
    void *reserved_explanation;
    size_t reserved_explanation_bytes;
    maelys_datalog_session_t *arena_next;
    maelys_datalog_result_t *active;
    maelys_datalog_result_t result_storage;
    uint64_t work_limit;
    int busy;
    int borrows_inputs; /* The reference solves the materialized EDB directly. */
    int reference_backend; /* Selected canonical descriptor, not a claimed name. */
    unsigned explanation_kinds;
    void *explanation_storage;
    size_t explanation_bytes;
    int owns_explanation_storage;
    const maelys_datalog_policy_t *policy_owner;
    maelys_datalog_session_t *workspace_next;
    uint64_t result_generation, explanation_generation;
    maelys_datalog_prepared_explanation_t *explanation_cache;
    maelys_datalog_internal_fact_t explanation_query; /* Result-scoped canonical values. */
    int pending_commit; /* Runtime-only candidate; no flag inserted into the retained payload. */
    maelys_datalog_session_inputs_t *retained_inputs;
    maelys_datalog_backend_transaction_solve_t transaction_solve;
    /* Same allocation as the session, reserved only when !borrows_inputs.
     * Every live entry is initialized before an external solve callback. */
    struct allocation_state *allocation; /* NULL on every FIXED path. */
    struct backend_payload solve_scratch[];
};
static void retained_commit(maelys_datalog_session_inputs_t *);
static void retained_abort(maelys_datalog_session_inputs_t *);
static maelys_datalog_status_t retained_deliver(maelys_datalog_session_inputs_t *,
    maelys_datalog_backend_output_t *, void **, maelys_datalog_diagnostic_t *);
static int retained_conflict(const maelys_datalog_session_inputs_t *,const void *,size_t);
static maelys_datalog_status_t retained_candidate(maelys_datalog_session_inputs_t *,
    const maelys_datalog_fact_t *, size_t, maelys_datalog_result_t **,
    maelys_datalog_diagnostic_t *);
static maelys_datalog_status_t session_solve_materialized(maelys_datalog_session_t *,
    maelys_datalog_result_t **, maelys_datalog_diagnostic_t *);
#include "src/runtime/maelys_datalog_allocation.inc"
#include "src/runtime/maelys_datalog_recycle.inc"
struct maelys_datalog_backend_output {
    maelys_datalog_result_t *result;
    maelys_datalog_status_t error;
    uint64_t work;
    size_t filter_count, filter_cost;
    int derived_quota;
};
struct maelys_datalog_prepared_explanation {
    maelys_datalog_result_t *owner;
    maelys_datalog_prepared_explanation_t *next;
    size_t storage_bytes, text_size;
    maelys_datalog_explanation_kind_t kind;
};
#define EXPLANATION_ALIGNMENT _Alignof(max_align_t)
#define EXPLANATION_HEADER_BYTES \
    ((sizeof(maelys_datalog_prepared_explanation_t) + EXPLANATION_ALIGNMENT - 1u) \
     / EXPLANATION_ALIGNMENT * EXPLANATION_ALIGNMENT)
static maelys_datalog_status_t output_fail(maelys_datalog_backend_output_t *out,
                                           maelys_datalog_status_t rc) {
    if (out && out->error == MAELYS_DATALOG_STATUS_OK)
        out->error = rc;
    return out ? out->error : rc;
}
maelys_datalog_status_t maelys_datalog_backend_charge(maelys_datalog_backend_output_t *out,
                                                      uint64_t units) {
    if (!out || !out->result)
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);
    if (out->error)
        return out->error;
    if (units > out->result->owner->work_limit - out->work)
        return output_fail(out, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    out->work += units;
    return MAELYS_DATALOG_STATUS_OK;
}
int maelys_datalog_backend_borrow_derived(maelys_datalog_backend_output_t *out,
    const maelys_datalog_fact_set_t *derived) {
    if (!out->result->owner->borrows_inputs) return 0;
    out->result->derived = *derived;
    return 1;
}
maelys_datalog_status_t maelys_datalog_backend_emit(maelys_datalog_backend_output_t *out,
                                                    const maelys_datalog_fact_t *in) {
    if (!out || !out->result || !in || !in->predicate || in->arity > MAELYS_DATALOG_MAX_TERMS)
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);
    if (out->error)
        return out->error;
    maelys_datalog_result_t *result = out->result;
    maelys_datalog_session_t *s = result->owner;
    const maelys_datalog_internal_ruleset_t *r = s->inputs->prepared;
    maelys_datalog_internal_fact_t fact = {0};
    fact.arity = (uint8_t)in->arity;
    if (!maelys_datalog_predicate_registry_find(&r->registry, in->predicate, in->arity,
                                                &fact.predicate_id))
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_FIELD);
    const maelys_datalog_predicate_entry_t *d =
        maelys_datalog_predicate_registry_get(&r->registry, fact.predicate_id);
    if (!(d->kind_flags & MAELYS_DATALOG_PRED_KIND_IDB) ||
        (d->kind_flags & (MAELYS_DATALOG_PRED_KIND_EDB | MAELYS_DATALOG_PRED_KIND_POLICY_FACT)))
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_FIELD);
    int found = 0;
    maelys_datalog_status_t rc = maelys_datalog_resolve_public_fact_terms(
        &s->inputs->symbols, in->terms, in->arity, &fact, &found, 1);
    if (rc != MAELYS_DATALOG_STATUS_OK)
        return output_fail(out, rc);
    if (!found)
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_FIELD);
    if (maelys_datalog_fact_set_contains(&result->derived, &fact))
        return MAELYS_DATALOG_STATUS_OK;
    if (result->derived.count >= s->resources.derived_facts) {
        out->derived_quota = s->resources.derived_facts < MAELYS_DATALOG_MAX_IDB_FACTS;
        return output_fail(out, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    }
    if (result->per_predicate[fact.predicate_id] >= MAELYS_DATALOG_MAX_FACTS_PER_PRED)
        return output_fail(out, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    result->derived.facts[result->derived.count++] = fact;
    result->derived.sorted = 0;
    ++result->per_predicate[fact.predicate_id];
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_backend_filter(maelys_datalog_backend_output_t *out,
                                                      const char *name, const char *semantic_id,
                                                      const unsigned char *value,
                                                      size_t value_length,
                                                      const unsigned char *pattern,
                                                      size_t pattern_length, int *matched) {
    if (!out || !out->result || !name || !semantic_id || !matched || (!value && value_length) ||
        (!pattern && pattern_length))
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT);
    if (out->error)
        return out->error;
    const maelys_datalog_internal_ruleset_t *r = out->result->owner->program.ruleset;
    const maelys_datalog_filter_definition_t *d = maelys_datalog_filter_by_name_in(r->modules, name);
    if (!d || strcmp(semantic_id, d->semantic_id))
        return output_fail(out, MAELYS_DATALOG_STATUS_UNSUPPORTED);
    int declared = 0;
    for (size_t i = 0; i < r->filter_program_count; ++i) {
        const maelys_datalog_filter_program_t *f = &r->filter_programs[i];
        if (f->kind == d->kind && f->pattern_length == pattern_length &&
            (!pattern_length ||
             !memcmp(pattern, r->filter_pattern_pool + f->pattern_offset, pattern_length))) {
            declared = 1;
            break;
        }
    }
    if (!declared)
        return output_fail(out, MAELYS_DATALOG_STATUS_INVALID_FIELD);
    size_t cost = 0;
    maelys_result_t rc = maelys_datalog_filter_cost_in(r->modules, d->kind, value_length, pattern_length, &cost);
    if (rc != MAELYS_OK)
        return output_fail(out, (maelys_datalog_status_t)rc);
    if (out->filter_count >= MAELYS_DATALOG_MAX_FILTER_EVALUATIONS ||
        cost > MAELYS_DATALOG_MAX_FILTER_COST_UNITS - out->filter_cost)
        return output_fail(out, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    ++out->filter_count;
    out->filter_cost += cost;
    rc = maelys_datalog_filter_evaluate_in(r->modules, d->kind, value, value_length, pattern, pattern_length,
                                        matched);
    return rc == MAELYS_OK ? MAELYS_DATALOG_STATUS_OK
                           : output_fail(out, (maelys_datalog_status_t)rc);
}

static maelys_datalog_status_t context_session_create_with_storage(maelys_datalog_context_t *context,
    const maelys_datalog_policy_t *policy, size_t index, const char *backend_name,
    uint64_t required, uint64_t work_limit, const maelys_datalog_backend_storage_t *storage,
    maelys_datalog_session_t **out) {
    if (out) *out = NULL;
    if (!context || !policy || !out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_context_is_sealed(context)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (!maelys_datalog_policy_is_live(policy)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (index >= policy->set.policy_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    if (policy->set.policies[index].modules != context) return MAELYS_DATALOG_STATUS_INVALID_FIELD;
    const maelys_datalog_backend_t *backend = maelys_datalog_context_backend(context, backend_name);
    if (!backend) return maelys_datalog_context_backend_v6(context, backend_name)
        ? MAELYS_DATALOG_STATUS_UNSUPPORTED : MAELYS_DATALOG_STATUS_NOT_FOUND;
    maelys_datalog_session_options_t options = {MAELYS_DATALOG_BACKEND_ABI_VERSION,
        sizeof(options), backend, required, work_limit};
    return session_create_with_storage(policy, index, &options, storage, out);
}

maelys_datalog_status_t maelys_datalog_context_session_create(maelys_datalog_context_t *context,
    const maelys_datalog_policy_t *policy, size_t index, const char *backend_name,
    uint64_t required, uint64_t work_limit, maelys_datalog_session_t **out) {
    return context_session_create_with_storage(context, policy, index, backend_name,
        required, work_limit, NULL, out);
}

static int backend_alignment_valid(size_t alignment) {
    return alignment && !(alignment & (alignment - 1u)) && alignment <= _Alignof(max_align_t);
}
static int backend_storage_valid(const maelys_datalog_backend_storage_t *storage) {
    return storage->struct_size == sizeof(*storage) && backend_alignment_valid(storage->alignment) &&
        ((!storage->bytes && !storage->size) || (storage->bytes &&
         !((uintptr_t)storage->bytes % storage->alignment) &&
         storage->size <= UINTPTR_MAX - (uintptr_t)storage->bytes));
}
static maelys_datalog_status_t query_backend_storage(const maelys_datalog_program_t *program,
    const maelys_datalog_backend_t *backend, size_t *bytes, size_t *alignment) {
    size_t n = 0, a = 0;
    maelys_datalog_status_t rc = maelys_datalog_callback_status(
        backend->storage_requirements(program, &n, &a));
    if (rc) return rc;
    if (!backend_alignment_valid(a)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    *bytes = n; *alignment = a;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_backend_storage_requirements(
    const maelys_datalog_policy_t *policy, size_t index, const maelys_datalog_backend_t *backend,
    size_t *bytes, size_t *alignment) {
    if (!policy || !bytes || !alignment) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!backend) backend = maelys_datalog_backend_reference();
    if (!maelys_datalog_backend_descriptor_valid(backend)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_policy_is_live(policy)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (index >= policy->set.policy_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    const maelys_datalog_program_t view = {.ruleset = &policy->set.policies[index]};
    return query_backend_storage(&view, backend, bytes, alignment);
}
maelys_datalog_status_t maelys_datalog_session_config_set_backend_storage(
    maelys_datalog_session_config_t *config, const maelys_datalog_backend_storage_t *storage) {
    if (!config || (storage && !backend_storage_valid(storage)))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    config->backend_storage = storage ? *storage : (maelys_datalog_backend_storage_t){0};
    return MAELYS_DATALOG_STATUS_OK;
}

static maelys_datalog_status_t session_create_with_storage(
    const maelys_datalog_policy_t *policy, size_t index,
    const maelys_datalog_session_options_t *options,
    const maelys_datalog_backend_storage_t *storage, maelys_datalog_session_t **out) {
    if (out)
        *out = NULL;
    if (!policy || !out)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_policy_is_live(policy)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (index >= policy->set.policy_count)
        return MAELYS_DATALOG_STATUS_NOT_FOUND;
    if (options && (options->abi_version != MAELYS_DATALOG_BACKEND_ABI_VERSION ||
                    options->struct_size != sizeof(*options) ||
                    (options->required_capabilities & ~MAELYS_DATALOG_CAP_ALL)))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_backend_t *b =
        options && options->backend ? options->backend : maelys_datalog_backend_reference();
    if (!maelys_datalog_backend_descriptor_valid(b))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_program_t view = {.ruleset = &policy->set.policies[index]};
    maelys_datalog_program_info_t info;
    maelys_datalog_program_info(&view, &info);
    uint64_t required = info.required_capabilities | (options ? options->required_capabilities : 0);
    if (options && options->work_limit)
        required |= MAELYS_DATALOG_CAP_WORK_LIMIT;
    if (required & ~b->capabilities)
        return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    size_t bytes, alignment;
    maelys_datalog_status_t requirement_status = query_backend_storage(&view, b, &bytes, &alignment);
    if (requirement_status) return requirement_status;
    const maelys_datalog_backend_storage_t empty = {sizeof(empty), NULL, 0, 1};
    if (!storage) storage = &empty;
    if (!backend_storage_valid(storage) || storage->size < bytes ||
        (bytes && !storage->bytes) || (storage->bytes && storage->alignment < alignment))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const int borrows_inputs = b->solve == maelys_datalog_backend_reference()->solve;
    if (!view.ruleset->loaded || !maelys_sha256_hex_is_lowercase(view.ruleset->sha256))
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    const session_layout_t layout = session_layout(!borrows_inputs, !policy->owns_storage);
    maelys_datalog_session_t *s = session_storage_acquire(layout.bytes);
    if (!s)
        return MAELYS_DATALOG_STATUS_INTERNAL;
    /* External payload entries are written before use; only metadata lives in
     * the fixed session prefix. Reference facts belong to the native result. */
    memset(s, 0, sizeof(*s));
    unsigned char *arena = (void *)s;
    const maelys_datalog_internal_ruleset_t *rules = view.ruleset;
    if (!policy->owns_storage) {
        maelys_datalog_internal_ruleset_t *copy = (void *)(arena + layout.snapshot);
        *copy = *rules; rules = copy;
    }
    maelys_datalog_internal_solve_result_t *workspace = maelys_datalog_solve_workspace_init(
        arena + layout.workspace, MAELYS_DATALOG_MAX_IDB_FACTS, 1);
    maelys_result_t rc = maelys_datalog_prepared_session_init_sized(
        arena + layout.prepared, rules, MAELYS_DATALOG_MAX_EDB_FACTS,
        MAELYS_DATALOG_MAX_EDB_FACTS, MAELYS_DATALOG_MAX_SYMBOLS,
        MAELYS_DATALOG_STRING_POOL_BYTES, workspace, &s->inputs);
    if (rc != MAELYS_OK) {
        free(s);
        return (maelys_datalog_status_t)rc;
    }
    s->program.ruleset = s->inputs->prepared;
    s->program.prepared_inputs = s->inputs;
    s->resources = (maelys_datalog_session_resources_t){
        sizeof(s->resources), MAELYS_DATALOG_RESOURCE_CONTRACT_VERSION,
        MAELYS_DATALOG_MEMORY_FIXED, 0, MAELYS_DATALOG_MAX_EDB_FACTS,
        MAELYS_DATALOG_MAX_IDB_FACTS, MAELYS_DATALOG_MAX_SYMBOLS, MAELYS_DATALOG_STRING_POOL_BYTES};
    if (!borrows_inputs) {
        s->canonical = s->solve_scratch[0].canonical;
        s->emitted = s->solve_scratch[0].derived;
    }
    s->backend = *b;
    s->reference_backend = b == maelys_datalog_backend_reference();
    s->borrows_inputs = borrows_inputs;
    memcpy(s->name, b->name, strlen(b->name) + 1u);
    memcpy(s->semantic_id, b->semantic_id, strlen(b->semantic_id) + 1u);
    s->backend.name = s->name;
    s->backend.semantic_id = s->semantic_id;
    s->work_limit = options && options->work_limit ? options->work_limit : UINT64_C(1048576);
    char program_fingerprint[65];
    maelys_datalog_status_t fingerprint_status =
        maelys_datalog_program_fingerprint(&s->program, program_fingerprint);
    if (fingerprint_status != MAELYS_DATALOG_STATUS_OK) {
        maelys_datalog_prepared_session_destroy(s->inputs);
        free(s);
        return fingerprint_status;
    }
    char identity[512];
    int n =
        snprintf(identity, sizeof(identity), "maelys-execution-v1\n%s\n%s\n%s\n%llu\n%llu\n%s\n",
                 program_fingerprint, s->name, s->semantic_id, (unsigned long long)required,
                 (unsigned long long)s->work_limit, MAELYS_DATALOG_SIZE_PROFILE_NAME);
    if (n < 0 || (size_t)n >= sizeof(identity) ||
        maelys_sha256_hex((const unsigned char *)identity, (size_t)n, s->execution_fingerprint)) {
        maelys_datalog_prepared_session_destroy(s->inputs);
        free(s);
        return MAELYS_DATALOG_STATUS_INTERNAL;
    }
    maelys_datalog_status_t status =
        maelys_datalog_callback_status(s->backend.prepare(&s->program, storage, &s->state));
    if (status != MAELYS_DATALOG_STATUS_OK) {
        s->backend.destroy(s->state);
        maelys_datalog_prepared_session_destroy(s->inputs);
        free(s);
        return status;
    }
    if (policy->owns_storage) {
        maelys_datalog_policy_retain_storage(policy);
        s->policy_owner = policy;
    }
    resource_session_track_legacy(s, layout.bytes, storage);
    *out = s;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_create_ex(
    const maelys_datalog_policy_t *policy, size_t index,
    const maelys_datalog_session_options_t *options, maelys_datalog_session_t **out) {
    return session_create_with_storage(policy, index, options, NULL, out);
}
maelys_datalog_status_t maelys_datalog_session_create(const maelys_datalog_policy_t *policy,
                                                      size_t index,
                                                      maelys_datalog_session_t **out) {
    return maelys_datalog_session_create_ex(policy, index, NULL, out);
}
maelys_datalog_status_t maelys_datalog_session_program(const maelys_datalog_session_t *s,
                                                       const maelys_datalog_program_t **out) {
    if (!s || !out)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    *out = &s->program;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_fingerprint(const maelys_datalog_session_t *s,
                                                           char out[65]) {
    if (!s || !out)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    memcpy(out, s->inputs->prepared->sha256, 65u);
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t
maelys_datalog_session_execution_fingerprint(const maelys_datalog_session_t *s, char out[65]) {
    if (!s || !out)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    memcpy(out, s->execution_fingerprint, 65u);
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_free(maelys_datalog_session_t *s) {
    if (!s)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (s->active || s->busy || s->retained_inputs)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    s->busy = 1;
    if (s->allocation) s->allocation->phase=ALLOCATION_DESTROY;
    s->backend.destroy(s->state);
    if (s->allocation) allocation_sweep(s->allocation,1);
    resource_session_unlink(s);
    maelys_datalog_prepared_session_destroy(s->inputs);
    destroy_explanation_workspace(s);
    if (s->policy_owner) maelys_datalog_policy_release_storage(s->policy_owner);
    if (!s->planned || s->owns_arena) session_storage_release(s, s->arena_bytes);
    return MAELYS_DATALOG_STATUS_OK;
}
static maelys_datalog_status_t solve_input_error(
    maelys_datalog_diagnostic_t *diag, maelys_datalog_status_t status,
    const char *format, ...) {
    if (diag) {
        diag->source = MAELYS_DATALOG_DIAGNOSTIC_SOLVE;
        diag->status = status;
        diag->code = MAELYS_DATALOG_DIAG_OPERATION_REJECTED;
        snprintf(diag->phase, sizeof(diag->phase), "input");
        va_list args;
        va_start(args, format);
        vsnprintf(diag->message, sizeof(diag->message), format, args);
        va_end(args);
        snprintf(diag->hint, sizeof(diag->hint),
                 "Fact and term indices are zero-based. Correct the batch and retry; no result was published.");
    }
    return status;
}

maelys_datalog_status_t maelys_datalog_policy_validate_input_facts(
    const maelys_datalog_policy_t *policy, size_t policy_index,
    const maelys_datalog_fact_t *facts, size_t count,
    maelys_datalog_diagnostic_t *diag) {
    maelys_datalog_status_t status = maelys_datalog_diagnostic_clear(diag);
    if (status) return status;
    if (!policy || (!facts && count)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_policy_is_live(policy)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (policy_index >= policy->set.policy_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;

    const maelys_datalog_predicate_registry_t *registry =
        &policy->set.policies[policy_index].registry;
    const char *last_name = NULL;
    size_t last_arity = 0;
    for (size_t i = 0; i < count; ++i) {
        const maelys_datalog_fact_t *fact = &facts[i];
        if (!fact->predicate)
            return solve_input_error(diag, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT,
                                     "Invalid fact at index %zu: predicate is NULL.", i);
        if (fact->arity > MAELYS_DATALOG_MAX_TERMS)
            return solve_input_error(diag, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT,
                                     "Invalid fact at index %zu (%.63s): arity %zu exceeds limit %u.",
                                     i, fact->predicate, fact->arity, MAELYS_DATALOG_MAX_TERMS);
        /* The selected registry and borrowed names are stable for this call. */
        if (last_name && fact->arity == last_arity &&
            (fact->predicate == last_name || strcmp(fact->predicate, last_name) == 0))
            continue;
        maelys_datalog_predicate_id_t pid;
        char message[sizeof(diag->message)];
        status = (maelys_datalog_status_t)maelys_datalog_check_input_predicate(
            registry, fact, i, &pid, message, sizeof(message));
        if (status) return solve_input_error(diag, status, "%s", message);
        last_name = fact->predicate;
        last_arity = fact->arity;
    }
    return MAELYS_DATALOG_STATUS_OK;
}

maelys_datalog_status_t maelys_datalog_session_solve(maelys_datalog_session_t *s,
                                                     const maelys_datalog_fact_t *facts,
                                                     size_t count, maelys_datalog_result_t **out,
                                                     maelys_datalog_diagnostic_t *diag) {
    if (out)
        *out = NULL;
    { maelys_datalog_status_t ds = maelys_datalog_diagnostic_clear(diag); if (ds) return ds; }
    if (!s || !out)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (s->busy || s->active || s->retained_inputs || s->transaction_solve)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (!facts && count)
        return solve_input_error(diag, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT,
                                 "Input batch is NULL but fact_count is %zu.", count);
    if (count > s->resources.input_facts && s->resources.input_facts < MAELYS_DATALOG_MAX_EDB_FACTS)
        return resource_failure(diag, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE,
                                "input_facts", count, s->resources.input_facts);
    if (count > s->resources.input_facts) {
        maelys_datalog_status_t rc = solve_input_error(diag, MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE,
                                 "Input batch contains %zu facts; EDB fact limit is %u (before deduplication).",
                                 count, MAELYS_DATALOG_MAX_EDB_FACTS);
        diagnostic_capacity(diag, MAELYS_DATALOG_LIMIT_MAX_EDB_FACTS,
                            count, MAELYS_DATALOG_MAX_EDB_FACTS);
        return rc;
    }
    maelys_datalog_status_t status = MAELYS_DATALOG_STATUS_OK;
    for (size_t i = 0; i < count && status == MAELYS_DATALOG_STATUS_OK; ++i) {
        if (!facts[i].predicate) {
            status = solve_input_error(diag, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT,
                                       "Invalid fact at index %zu: predicate is NULL.", i);
            break;
        }
        if (facts[i].arity > MAELYS_DATALOG_MAX_TERMS) {
            status = solve_input_error(diag, MAELYS_DATALOG_STATUS_INVALID_ARGUMENT,
                                       "Invalid fact at index %zu (%.63s): arity %zu exceeds limit %u.",
                                       i, facts[i].predicate, facts[i].arity, MAELYS_DATALOG_MAX_TERMS);
            break;
        }
        for (size_t j = 0; j < facts[i].arity; ++j) {
            status = maelys_datalog_validate_value(&facts[i].terms[j], 0);
            if (status != MAELYS_DATALOG_STATUS_OK) {
                solve_input_error(diag, status,
                                  "Invalid fact at index %zu (%.63s), term %zu: %s (kind %d).",
                                  i, facts[i].predicate, j,
                                  facts[i].terms[j].kind == MAELYS_DATALOG_VALUE_SYMBOL
                                      ? "NULL symbol" : "unsupported value kind",
                                  (int)facts[i].terms[j].kind);
                break;
            }
        }
    }
    if (status == MAELYS_DATALOG_STATUS_OK) {
        char message[256] = {0};
        status = (maelys_datalog_status_t)maelys_datalog_prepared_session_materialize_inputs_diagnosed_capacity(
            s->inputs, facts, count, message, sizeof(message), diag);
        if (status != MAELYS_DATALOG_STATUS_OK)
            solve_input_error(diag, status, "%s", message[0] ? message : "Input materialization failed.");
        if (status != MAELYS_DATALOG_STATUS_OK && s->inputs->quota_field)
            resource_failure(diag, status, s->inputs->quota_field,
                             s->inputs->quota_observed, s->inputs->quota_limit);
    }
    if (status != MAELYS_DATALOG_STATUS_OK)
        return status;
    return session_solve_materialized(s, out, diag);
}
static maelys_datalog_status_t session_solve_materialized(maelys_datalog_session_t *s,
    maelys_datalog_result_t **out, maelys_datalog_diagnostic_t *diag) {
    maelys_datalog_status_t status = MAELYS_DATALOG_STATUS_OK;
    /* Canonical public facts exist for external backends only. */
    size_t canonical_count = (s->borrows_inputs || s->transaction_solve) ? 0 : s->inputs->edb.fact_set.count;
    maelys_datalog_fact_t *canonical =
        canonical_count ? s->canonical : NULL;
    if (canonical_count) memset(canonical, 0, canonical_count * sizeof(*canonical));
    for (size_t i = 0; i < canonical_count; ++i) {
        status = (maelys_datalog_status_t)maelys_datalog_export_fact(
            s->inputs->prepared, &s->inputs->symbols, &s->inputs->edb.fact_set.facts[i], &canonical[i]);
        if (status != MAELYS_DATALOG_STATUS_OK) {
            return status;
        }
    }
    maelys_datalog_result_t *result = &s->result_storage;
    memset(result, 0, sizeof(*result));
    result->owner = s;
    if (!s->borrows_inputs)
        maelys_datalog_fact_set_init(&result->derived, s->emitted, s->resources.derived_facts);
    maelys_datalog_backend_output_t output = {.result=result};
    s->busy = 1;
    if (s->allocation) allocation_begin(s->allocation,ALLOCATION_SOLVE);
    status = maelys_datalog_callback_status(s->transaction_solve
        ? retained_deliver(s->retained_inputs, &output, &result->state, diag)
        : s->backend.solve(s->state, canonical, canonical_count, &output, &result->state, diag));
    if (output.error)
        status = output.error;
    if (s->allocation && s->allocation->error) {
        status=s->allocation->error;
        allocation_copy_diagnostic(diag,&s->allocation->diagnostic);
    }
    if (status == MAELYS_DATALOG_STATUS_OK && !s->borrows_inputs)
        status = (maelys_datalog_status_t)maelys_datalog_fact_set_sort(&result->derived);
    if (status != MAELYS_DATALOG_STATUS_OK) {
        if (output.derived_quota && !(s->allocation && s->allocation->error))
            resource_failure(diag, status, "derived_facts", s->resources.derived_facts + 1u,
                             s->resources.derived_facts);
        if (s->allocation) s->allocation->phase=ALLOCATION_ABORT;
        s->backend.destroy_result(s->state, result->state);
        if (s->allocation) allocation_sweep(s->allocation,0);
        memset(result, 0, sizeof(*result));
        s->busy = 0;
        if (diag) diag->status = status;
        if (diag && diag->source == MAELYS_DATALOG_DIAGNOSTIC_NONE) {
            diag->source = MAELYS_DATALOG_DIAGNOSTIC_SOLVE;
            diag->status = status;
            diag->code = MAELYS_DATALOG_DIAG_OPERATION_REJECTED;
            snprintf(diag->phase, sizeof(diag->phase), "backend");
            snprintf(diag->message, sizeof(diag->message), "backend failed: %s",
                     maelys_datalog_status_name(status));
        }
        return status;
    }
    ++s->result_generation; /* Cache is cleared on release, including at wrap. */
    s->active = result;
    if (!s->pending_commit) {
        if (s->allocation) s->allocation->phase=ALLOCATION_COMMIT;
        s->backend.commit(s->state, result->state);
        if (s->allocation) allocation_adopt(s->allocation);
        retained_commit(s->retained_inputs);
    }
    if (s->allocation) s->allocation->phase=ALLOCATION_IDLE;
    s->busy = 0;
    *out = result;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_solve_candidate(maelys_datalog_session_t *s,
    const maelys_datalog_fact_t *facts, size_t count, maelys_datalog_result_t **out,
    maelys_datalog_diagnostic_t *diag) {
    if (s && s->retained_inputs)
        return retained_candidate(s->retained_inputs, facts, count, out, diag);
    if (!s || s->busy || s->active)
        return maelys_datalog_session_solve(s, facts, count, out, diag);
    s->pending_commit = 1;
    maelys_datalog_status_t rc = maelys_datalog_session_solve(s, facts, count, out, diag);
    if (rc) s->pending_commit = 0;
    return rc;
}
maelys_datalog_status_t maelys_datalog_session_solve_edb_candidate(maelys_datalog_session_t *s,
    const maelys_datalog_input_edb_t *edb, maelys_datalog_result_t **out,
    maelys_datalog_diagnostic_t *diag) {
    const maelys_datalog_fact_t *facts = NULL;
    size_t count = 0;
    if (out) *out = NULL;
    maelys_datalog_status_t rc = maelys_datalog_input_edb_view(edb, &facts, &count);
    return rc ? rc : maelys_datalog_session_solve_candidate(s, facts, count, out, diag);
}
void maelys_datalog_result_commit(maelys_datalog_result_t *result) {
    maelys_datalog_session_t *s = result->owner;
    /* Only runtime adapters can hold an unpublished candidate. */
    if (!s->pending_commit) return;
    s->busy = 1;
    s->pending_commit = 0;
    if (s->allocation) s->allocation->phase=ALLOCATION_COMMIT;
    s->backend.commit(s->state, result->state);
    if (s->allocation) allocation_adopt(s->allocation);
    retained_commit(s->retained_inputs);
    s->busy = 0;
}
static maelys_datalog_status_t query_predicate(const maelys_datalog_result_t *result,
                                               const char *predicate, size_t arity,
                                               maelys_datalog_predicate_id_t *pid) {
    if (!result || !result->owner || !predicate)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (result->owner->busy)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (arity > MAELYS_DATALOG_MAX_TERMS)
        return MAELYS_DATALOG_STATUS_INVALID_FIELD;
    return (maelys_datalog_status_t)maelys_datalog_validate_query_predicate(
        result->owner->program.ruleset, predicate, arity, pid);
}
maelys_datalog_status_t maelys_datalog_result_query(const maelys_datalog_result_t *result,
                                                    const char *predicate,
                                                    const maelys_datalog_value_t *terms,
                                                    size_t arity, int *present) {
    if (!present)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_internal_fact_t fact = {0};
    maelys_datalog_status_t rc = query_predicate(result, predicate, arity, &fact.predicate_id);
    if (rc != MAELYS_DATALOG_STATUS_OK)
        return rc;
    fact.arity = (uint8_t)arity;
    int found;
    rc = maelys_datalog_resolve_public_fact_terms(&result->owner->inputs->symbols, terms, arity,
                                             &fact, &found, 0);
    if (rc != MAELYS_DATALOG_STATUS_OK)
        return rc;
    int answer = 0;
    if (found) {
        const maelys_datalog_internal_ruleset_t *r = result->owner->program.ruleset;
        for (size_t i = 0; i < r->fact_count; ++i)
            if (maelys_datalog_fact_equals(&r->facts[i], &fact))
                answer = 1;
        if (maelys_datalog_fact_set_contains(&result->owner->inputs->edb.fact_set, &fact) ||
            maelys_datalog_fact_set_contains(&result->derived, &fact))
            answer = 1;
    }
    *present = answer;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_result_enumerate(const maelys_datalog_result_t *result,
                                                        const char *predicate, size_t arity,
                                                        maelys_datalog_fact_view_t *out,
                                                        size_t capacity, size_t *count) {
    if (!count || (!out && capacity) || capacity > SIZE_MAX / sizeof(*out))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_predicate_id_t pid;
    maelys_datalog_status_t rc = query_predicate(result, predicate, arity, &pid);
    if (rc != MAELYS_DATALOG_STATUS_OK)
        return rc;
    size_t n = 0;
    for (size_t i = 0; i < result->derived.count; ++i) {
        const maelys_datalog_internal_fact_t *f = &result->derived.facts[i];
        if (f->predicate_id != pid)
            continue;
        if (n < capacity) {
            maelys_datalog_fact_view_t v = {0};
            v.arity = f->arity;
            for (size_t t = 0; t < arity; ++t) {
                v.terms[t].kind = (maelys_datalog_value_kind_t)maelys_datalog_fact_kind(f, t);
                if (maelys_datalog_fact_kind(f, t) == MAELYS_DATALOG_TERM_SYMBOL)
                    v.terms[t].as.symbol_id = maelys_datalog_fact_symbol(f, t);
                else if (maelys_datalog_fact_kind(f, t) == MAELYS_DATALOG_TERM_INT)
                    v.terms[t].as.integer = maelys_datalog_fact_integer(f, t);
                else
                    v.terms[t].as.boolean = maelys_datalog_fact_boolean(f, t);
            }
            out[n] = v;
        }
        ++n;
    }
    *count = n;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_result_derived_fact_count(
    const maelys_datalog_result_t *result, size_t *out_count) {
    if (!result || !result->owner || !out_count)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (result->owner->busy)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    *out_count = result->derived.count;
    return MAELYS_DATALOG_STATUS_OK;
}

maelys_datalog_status_t maelys_datalog_result_symbol_text(const maelys_datalog_result_t *result,
                                                          uint32_t id, const char **text,
                                                          size_t *length) {
    if (!result || !result->owner || !text || !length)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_symbol_table_t *symbols = &result->owner->inputs->symbols;
    if (!maelys_datalog_symbol_id_is_valid(symbols, id))
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    *text = maelys_datalog_symbol_text(symbols, id);
    *length = symbols->entries[id - 1u].len;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_explanation_storage_bound(
    const maelys_datalog_session_t *s, maelys_datalog_explanation_kind_t kind,
    size_t *bytes, size_t *alignment) {
    if (!s || !bytes || !alignment ||
        (kind != MAELYS_DATALOG_EXPLAIN_TRUE && kind != MAELYS_DATALOG_EXPLAIN_FALSE))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (s->busy) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (!s->reference_backend) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    size_t n = sizeof(maelys_datalog_explanation_t), a = _Alignof(maelys_datalog_explanation_t);
    if (kind == MAELYS_DATALOG_EXPLAIN_FALSE) {
        maelys_result_t rc = maelys_datalog_why_false_storage_bound(&n, &a);
        if (rc) return (maelys_datalog_status_t)rc;
    }
    if (!a || (a & (a - 1u)) || a > EXPLANATION_ALIGNMENT ||
        n > SIZE_MAX - EXPLANATION_HEADER_BYTES)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    *bytes = EXPLANATION_HEADER_BYTES + n;
    *alignment = EXPLANATION_ALIGNMENT;
    return MAELYS_DATALOG_STATUS_OK;
}

static maelys_datalog_status_t explanation_available(
    const maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind) {
    if (!result || !result->owner ||
        (kind != MAELYS_DATALOG_EXPLAIN_TRUE && kind != MAELYS_DATALOG_EXPLAIN_FALSE))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (result->owner->busy || result->owner->pending_commit || result->owner->active != result)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    uint64_t cap = kind == MAELYS_DATALOG_EXPLAIN_TRUE
        ? MAELYS_DATALOG_CAP_EXPLAIN_TRUE : MAELYS_DATALOG_CAP_EXPLAIN_FALSE;
    return result->owner->backend.capabilities & cap
        ? MAELYS_DATALOG_STATUS_OK : MAELYS_DATALOG_STATUS_UNSUPPORTED;
}
maelys_datalog_status_t maelys_datalog_result_explanation_storage_requirements(
    const maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    size_t *bytes, size_t *alignment) {
    if (!bytes || !alignment) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_status_t rc = explanation_available(result, kind);
    if (rc) return rc;
    maelys_datalog_session_t *s = result->owner;
    size_t n = 0, a = 0;
    s->busy = 1;
    rc = maelys_datalog_callback_status(s->backend.explanation_storage_requirements(
        s->state, result->state, kind, &n, &a));
    s->busy = 0;
    if (rc) return rc;
    if (!n || !a || (a & (a - 1u)) || a > EXPLANATION_ALIGNMENT ||
        n > SIZE_MAX - EXPLANATION_HEADER_BYTES)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    *bytes = EXPLANATION_HEADER_BYTES + n;
    *alignment = EXPLANATION_ALIGNMENT;
    return MAELYS_DATALOG_STATUS_OK;
}
static int explanation_overlap(const void *a, size_t an, const void *b, size_t bn) {
    uintptr_t x = (uintptr_t)a, y = (uintptr_t)b;
    return x <= y ? y - x < an : x - y < bn;
}

/* Workspace ownership is checked only at creation/destruction, not on the hot
 * path. The intrusive registry allocates nothing. Separate sessions may be
 * created concurrently; no callback or allocator runs while holding the lock. */
static atomic_flag workspace_lock = ATOMIC_FLAG_INIT;
static maelys_datalog_session_t *workspaces;
static void lock_workspaces(void) {
    while (atomic_flag_test_and_set_explicit(&workspace_lock, memory_order_acquire)) {}
}
static void unlock_workspaces(void) {
    atomic_flag_clear_explicit(&workspace_lock, memory_order_release);
}
static maelys_datalog_status_t configure_explanation_workspace(
    maelys_datalog_session_t *s, const maelys_datalog_session_config_t *config) {
    if (!config->explanation_kinds) return MAELYS_DATALOG_STATUS_OK;
    if (!s->reference_backend) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    size_t bound = 0;
    for (unsigned k = MAELYS_DATALOG_EXPLAIN_TRUE; k <= MAELYS_DATALOG_EXPLAIN_FALSE; k <<= 1) {
        if (!(config->explanation_kinds & k)) continue;
        uint64_t capability = k == MAELYS_DATALOG_EXPLAIN_TRUE
            ? MAELYS_DATALOG_CAP_EXPLAIN_TRUE : MAELYS_DATALOG_CAP_EXPLAIN_FALSE;
        if (!(s->backend.capabilities & capability)) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
        size_t bytes, alignment;
        maelys_datalog_status_t rc = maelys_datalog_session_explanation_storage_bound(
            s, (maelys_datalog_explanation_kind_t)k, &bytes, &alignment);
        if (rc) return rc;
        if (bytes > bound) bound = bytes;
    }
    void *storage = config->explanation_storage;
    size_t bytes = storage ? config->explanation_bytes : bound;
    if (bytes < bound) return MAELYS_DATALOG_STATUS_STORAGE_TOO_SMALL;
    if (!storage) {
        storage = malloc(bytes);
        if (!storage) return MAELYS_DATALOG_STATUS_INTERNAL;
    }
    lock_workspaces();
    for (maelys_datalog_session_t *p = workspaces; p; p = p->workspace_next) {
        if (explanation_overlap(storage, bytes, p->explanation_storage, p->explanation_bytes)) {
            unlock_workspaces();
            if (!config->explanation_storage) free(storage);
            return MAELYS_DATALOG_STATUS_INVALID_STATE;
        }
    }
    s->explanation_storage = storage;
    s->explanation_bytes = bytes;
    s->owns_explanation_storage = !config->explanation_storage;
    s->explanation_kinds = config->explanation_kinds;
    s->workspace_next = workspaces;
    workspaces = s;
    unlock_workspaces();
    return MAELYS_DATALOG_STATUS_OK;
}
static void destroy_explanation_workspace(maelys_datalog_session_t *s) {
    if (!s->explanation_storage) return;
    lock_workspaces();
    maelys_datalog_session_t **link = &workspaces;
    while (*link != s) link = &(*link)->workspace_next;
    *link = s->workspace_next;
    unlock_workspaces();
    if (s->owns_explanation_storage) free(s->explanation_storage);
}
/* Diagnosed variants use caller storage only; no result/session error cache. */
static maelys_datalog_status_t explanation_rejection(maelys_datalog_diagnostic_t *d,
    maelys_datalog_status_t rc, const char *predicate, size_t arity,
    const char *message, const char *hint) {
    if (!rc || !d) return rc;
    d->source = MAELYS_DATALOG_DIAGNOSTIC_SOLVE; d->status = rc;
    d->code = MAELYS_DATALOG_DIAG_OPERATION_REJECTED;
    d->present |= MAELYS_DATALOG_DIAGNOSTIC_PREDICATE;
    d->arity = arity;
    snprintf(d->predicate, sizeof(d->predicate), "%s", predicate ? predicate : "");
    snprintf(d->phase, sizeof(d->phase), "explanation");
    if (!d->message[0]) {
        if (!message) message = rc == MAELYS_DATALOG_STATUS_NOT_FOUND
            ? "query symbol absent from the result" : rc == MAELYS_DATALOG_STATUS_UNSUPPORTED
            ? "explanation kind not supported by the backend" : "explanation preparation failed";
        if (!hint) hint = rc == MAELYS_DATALOG_STATUS_NOT_FOUND
            ? "query a symbol the result contains" : rc == MAELYS_DATALOG_STATUS_UNSUPPORTED
            ? "use a backend that supports this explanation kind"
            : "check the result lifetime, query, kind and explanation storage";
        snprintf(d->message, sizeof(d->message), "%s", message);
        snprintf(d->hint, sizeof(d->hint), "%s", hint);
    }
    return rc;
}
static maelys_datalog_status_t prepare_explanation(
    maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    void *storage, size_t bytes, maelys_datalog_prepared_explanation_t **out, maelys_datalog_diagnostic_t *diag) {
    if (!storage || !out || (uintptr_t)storage % EXPLANATION_ALIGNMENT ||
        bytes > UINTPTR_MAX - (uintptr_t)storage)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_status_t rc = explanation_available(result, kind);
    if (rc) return rc;
    maelys_datalog_predicate_id_t pid;
    rc = query_predicate(result, predicate, arity, &pid);
    if (rc) return explanation_rejection(diag, rc, predicate, arity,
        "unknown or non-query predicate", "query a declared query predicate with its declared arity");
    maelys_datalog_session_t *s = result->owner;
    maelys_datalog_internal_term_t checked[MAELYS_DATALOG_MAX_TERMS];
    int found;
    rc = maelys_datalog_resolve_public_terms(&s->inputs->symbols, terms, arity, checked,
                                             &found, 0);
    if (rc) return rc;
    if (!found) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    size_t needed_bytes, alignment;
    rc = maelys_datalog_result_explanation_storage_requirements(result, kind, &needed_bytes, &alignment);
    if (rc) return rc;
    if (bytes < needed_bytes) return MAELYS_DATALOG_STATUS_STORAGE_TOO_SMALL;
    for (maelys_datalog_prepared_explanation_t *p = result->explanations; p; p = p->next)
        if (explanation_overlap(storage, bytes, p, p->storage_bytes))
            return MAELYS_DATALOG_STATUS_INVALID_STATE;
    size_t needed = SIZE_MAX;
    s->busy = 1;
    rc = maelys_datalog_callback_status(s->backend.explanation_prepare(
        s->state, result->state, kind, predicate, terms, arity,
        (unsigned char *)storage + EXPLANATION_HEADER_BYTES,
        needed_bytes - EXPLANATION_HEADER_BYTES, &needed));
    s->busy = 0;
    if (rc) return rc;
    if (needed == SIZE_MAX) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    maelys_datalog_prepared_explanation_t *p = storage;
    *p = (maelys_datalog_prepared_explanation_t){
        result, result->explanations, bytes, needed, kind};
    result->explanations = p;
    *out = p;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_result_prepare_explanation_diagnosed(
    maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    void *storage, size_t bytes, maelys_datalog_prepared_explanation_t **out,
    maelys_datalog_diagnostic_t *diag) {
    maelys_datalog_status_t rc = maelys_datalog_diagnostic_clear(diag);
    if (rc) return rc;
    rc = prepare_explanation(result, kind, predicate, terms, arity, storage, bytes, out, diag);
    return explanation_rejection(diag, rc, predicate, arity, NULL, NULL);
}
maelys_datalog_status_t maelys_datalog_result_prepare_explanation(
    maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    void *storage, size_t bytes, maelys_datalog_prepared_explanation_t **out) {
    return maelys_datalog_result_prepare_explanation_diagnosed(
        result, kind, predicate, terms, arity, storage, bytes, out, NULL);
}
static maelys_datalog_status_t prepared_valid(const maelys_datalog_prepared_explanation_t *p) {
    if (!p) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!p->owner) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    maelys_datalog_status_t rc = explanation_available(p->owner, p->kind);
    if (rc) return rc;
    for (const maelys_datalog_prepared_explanation_t *q = p->owner->explanations; q; q = q->next)
        if (q == p) return MAELYS_DATALOG_STATUS_OK;
    return MAELYS_DATALOG_STATUS_INVALID_STATE;
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_text_size(
    const maelys_datalog_prepared_explanation_t *p, size_t *out) {
    if (!out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_status_t rc = prepared_valid(p);
    if (rc) return rc;
    *out = p->text_size;
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_write_text(
    const maelys_datalog_prepared_explanation_t *p, char *text, size_t capacity) {
    if (!text) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_status_t rc = prepared_valid(p);
    if (rc) return rc;
    if (capacity > UINTPTR_MAX - (uintptr_t)text ||
        explanation_overlap(text, capacity, p, p->storage_bytes))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (capacity <= p->text_size) {
        if (capacity) text[0] = '\0';
        return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
    }
    maelys_datalog_session_t *s = p->owner->owner;
    s->busy = 1;
    rc = maelys_datalog_callback_status(s->backend.explanation_write_text(
        s->state, p->owner->state, p->kind,
        (const unsigned char *)p + EXPLANATION_HEADER_BYTES, text, capacity));
    s->busy = 0;
    if (!rc && memchr(text, '\0', p->text_size + 1u) != text + p->text_size)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    return rc;
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_release(
    maelys_datalog_prepared_explanation_t *p) {
    maelys_datalog_status_t rc = prepared_valid(p);
    if (rc) return rc;
    maelys_datalog_prepared_explanation_t **link = &p->owner->explanations;
    while (*link != p) link = &(*link)->next;
    *link = p->next;
    memset(p, 0, sizeof(*p));
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_result_explain_text_in(
    maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    void *storage, size_t storage_bytes, char *text, size_t capacity, size_t *required) {
    if (!text || !required || !storage ||
        capacity > UINTPTR_MAX - (uintptr_t)text ||
        explanation_overlap(text, capacity, storage, storage_bytes))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_prepared_explanation_t *p = NULL;
    maelys_datalog_status_t rc = maelys_datalog_result_prepare_explanation(
        result, kind, predicate, terms, arity, storage, storage_bytes, &p);
    if (rc) return rc;
    rc = maelys_datalog_prepared_explanation_text_size(p, required);
    if (!rc) rc = maelys_datalog_prepared_explanation_write_text(p, text, capacity);
    maelys_datalog_status_t released = maelys_datalog_prepared_explanation_release(p);
    return rc ? rc : released;
}

static void clear_explanation_cache(maelys_datalog_session_t *s) {
    if (s->explanation_cache) {
        (void)maelys_datalog_prepared_explanation_release(s->explanation_cache);
        s->explanation_cache = NULL;
    }
}
static maelys_datalog_status_t cached_explain_text(maelys_datalog_result_t *result,
    maelys_datalog_explanation_kind_t kind, const char *predicate,
    const maelys_datalog_value_t *terms, size_t arity,
    char *text, size_t capacity, size_t *required, maelys_datalog_diagnostic_t *diag) {
    maelys_datalog_session_t *s = result->owner;
    if (!(s->explanation_kinds & (unsigned)kind))
        return explanation_rejection(diag, MAELYS_DATALOG_STATUS_UNSUPPORTED, predicate, arity,
            "explanation kind not reserved at prepare", "reserve this explanation kind when preparing the session");
    /* A borrowed workspace is also visible to its owner. Reject output aliases
     * before touching the cache: even a size query must not overwrite its handle. */
    if (explanation_overlap(required, sizeof(*required), s->explanation_storage, s->explanation_bytes) ||
        (text && (capacity > UINTPTR_MAX - (uintptr_t)text ||
                  explanation_overlap(text, capacity, s->explanation_storage, s->explanation_bytes) ||
                  explanation_overlap(required, sizeof(*required), text, capacity))))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_internal_fact_t query = {0};
    maelys_datalog_status_t rc = query_predicate(result, predicate, arity, &query.predicate_id);
    if (rc) return rc;
    query.arity = (uint8_t)arity;
    int found = 0;
    rc = maelys_datalog_resolve_public_fact_terms(&s->inputs->symbols,
        terms, arity, &query, &found, 0);
    if (rc) return rc;
    if (!found) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    if (!s->explanation_cache || s->explanation_generation != s->result_generation ||
        s->explanation_cache->kind != kind ||
        !maelys_datalog_fact_equals(&query, &s->explanation_query)) {
        clear_explanation_cache(s);
        rc = prepare_explanation(result, kind, predicate, terms, arity,
            s->explanation_storage, s->explanation_bytes, &s->explanation_cache, diag);
        if (rc) return rc;
        s->explanation_query = query;
        s->explanation_generation = s->result_generation;
    }
    *required = s->explanation_cache->text_size;
    return text ? maelys_datalog_prepared_explanation_write_text(s->explanation_cache, text, capacity)
                : MAELYS_DATALOG_STATUS_OK;
}
static maelys_datalog_status_t result_explain_text(const maelys_datalog_result_t *result,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    char *text, size_t capacity, size_t *required, int why_false, maelys_datalog_diagnostic_t *diag) {
    if (!required || (!text && capacity)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_predicate_id_t pid;
    maelys_datalog_status_t rc = query_predicate(result, predicate, arity, &pid);
    if (rc) return explanation_rejection(diag, rc, predicate, arity,
        "unknown or non-query predicate", "query a declared query predicate with its declared arity");
    maelys_datalog_explanation_kind_t kind = why_false ? MAELYS_DATALOG_EXPLAIN_FALSE : MAELYS_DATALOG_EXPLAIN_TRUE;
    rc = explanation_available(result, kind);
    if (rc) return rc;
    if (result->owner->explanation_kinds)
        return cached_explain_text((maelys_datalog_result_t *)result, kind,
                                  predicate, terms, arity, text, capacity, required, diag);
    size_t bytes, alignment;
    rc = maelys_datalog_result_explanation_storage_requirements(result, kind, &bytes, &alignment);
    if (rc) return rc;
    void *storage = malloc(bytes);
    if (!storage) return MAELYS_DATALOG_STATUS_INTERNAL;
    maelys_datalog_prepared_explanation_t *p = NULL;
    rc = prepare_explanation((maelys_datalog_result_t *)result,
        kind, predicate, terms, arity, storage, bytes, &p, diag);
    if (!rc) {
        *required = p->text_size;
        if (text) rc = maelys_datalog_prepared_explanation_write_text(p, text, capacity);
        (void)maelys_datalog_prepared_explanation_release(p);
    }
    free(storage);
    return rc;
}
maelys_datalog_status_t maelys_datalog_result_explain_text_diagnosed(
    const maelys_datalog_result_t *result, maelys_datalog_explanation_kind_t kind,
    const char *predicate, const maelys_datalog_value_t *terms, size_t arity,
    char *text, size_t capacity, size_t *required, maelys_datalog_diagnostic_t *diag) {
    maelys_datalog_status_t rc = maelys_datalog_diagnostic_clear(diag);
    if (rc) return rc;
    if (kind != MAELYS_DATALOG_EXPLAIN_TRUE && kind != MAELYS_DATALOG_EXPLAIN_FALSE)
        rc = MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    else rc = result_explain_text(result, predicate, terms, arity, text, capacity, required,
                                 kind == MAELYS_DATALOG_EXPLAIN_FALSE, diag);
    return explanation_rejection(diag, rc, predicate, arity, NULL, NULL);
}
maelys_datalog_status_t
maelys_datalog_result_explain_true_text(const maelys_datalog_result_t *result,
                                        const char *predicate,
                                        const maelys_datalog_value_t *terms, size_t arity,
                                        char *text, size_t capacity, size_t *required) {
    return result_explain_text(result, predicate, terms, arity, text, capacity, required, 0, NULL);
}
maelys_datalog_status_t
maelys_datalog_result_explain_false_text(const maelys_datalog_result_t *result,
                                         const char *predicate,
                                         const maelys_datalog_value_t *terms, size_t arity,
                                         char *text, size_t capacity, size_t *required) {
    return result_explain_text(result, predicate, terms, arity, text, capacity, required, 1, NULL);
}
maelys_datalog_status_t maelys_datalog_result_free(maelys_datalog_result_t *result) {
    if (!result || !result->owner)
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_session_t *s = result->owner;
    if (s->busy || s->active != result)
        return MAELYS_DATALOG_STATUS_INVALID_STATE;
    for (maelys_datalog_prepared_explanation_t *p = result->explanations; p; p = p->next)
        if (p != s->explanation_cache) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    clear_explanation_cache(s);
    s->busy = 1;
    if (s->allocation) s->allocation->phase=s->pending_commit?ALLOCATION_ABORT:ALLOCATION_CLEANUP;
    s->backend.destroy_result(s->state, result->state);
    if (s->allocation) allocation_sweep(s->allocation,0);
    if (s->pending_commit) retained_abort(s->retained_inputs);
    s->active = NULL;
    s->pending_commit = 0;
    s->busy = 0;
    memset(result, 0, sizeof(*result));
    return MAELYS_DATALOG_STATUS_OK;
}

maelys_datalog_status_t maelys_datalog_session_config_set_backend(
    maelys_datalog_session_config_t *c, const maelys_datalog_backend_t *b) {
    if (!c) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!b) {
        maelys_datalog_context_release(c->context); c->context = NULL;
        c->custom_backend = 0; c->use_v6 = 0; c->transaction_solve = NULL; return MAELYS_DATALOG_STATUS_OK;
    }
    if (!maelys_datalog_backend_descriptor_valid(b)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (strlen(b->name) >= sizeof(c->backend_name) || strlen(b->semantic_id) >= sizeof(c->backend_semantic_id))
        return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
    maelys_datalog_context_release(c->context); c->context = NULL;
    c->backend = *b;
    strcpy(c->backend_name, b->name); strcpy(c->backend_semantic_id, b->semantic_id);
    c->backend.name = c->backend_name; c->backend.semantic_id = c->backend_semantic_id;
    c->custom_backend = 1; c->use_v6 = 0;
    c->transaction_solve = NULL;
    c->canonical_reference = b == maelys_datalog_backend_reference();
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_session_config_set_requirements(
    maelys_datalog_session_config_t *c, uint64_t capabilities, uint64_t work_limit) {
    if (!c || (capabilities & ~MAELYS_DATALOG_CAP_ALL)) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    c->required_capabilities = capabilities; c->work_limit = work_limit;
    return MAELYS_DATALOG_STATUS_OK;
}
static maelys_datalog_status_t structured_valid(const maelys_datalog_prepared_explanation_t *p,
    void *out, size_t bytes) {
    if (!out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    maelys_datalog_status_t rc = prepared_valid(p);
    if (rc) return rc;
    if (!p->owner->owner->reference_backend) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    if (bytes > UINTPTR_MAX - (uintptr_t)out || explanation_overlap(out, bytes, p, p->storage_bytes))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    return MAELYS_DATALOG_STATUS_OK;
}
static const void *structured_payload(const maelys_datalog_prepared_explanation_t *p) {
    return (const unsigned char *)p + EXPLANATION_HEADER_BYTES;
}
static maelys_datalog_status_t export_value(const maelys_datalog_symbol_table_t *symbols,
    const maelys_datalog_internal_term_t *v, maelys_datalog_value_t *out) {
    maelys_datalog_ir_term_t term;
    maelys_result_t rc = maelys_datalog_export_ir_term(symbols, v, &term);
    if (rc) return (maelys_datalog_status_t)rc;
    out->kind = (maelys_datalog_value_kind_t)term.kind;
    switch (term.kind) {
    case MAELYS_DATALOG_IR_SYMBOL: out->as.symbol = term.as.symbol; break;
    case MAELYS_DATALOG_IR_INTEGER: out->as.integer = term.as.integer; break;
    case MAELYS_DATALOG_IR_BOOLEAN: out->as.boolean = term.as.boolean; break;
    default: return MAELYS_DATALOG_STATUS_INVALID_STATE;
    }
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_info(
    const maelys_datalog_prepared_explanation_t *p, maelys_datalog_explanation_info_t *out) {
    maelys_datalog_status_t rc = structured_valid(p, out, sizeof(*out)); if (rc) return rc;
    memset(out, 0, sizeof(*out)); out->kind = p->kind;
    if (p->kind == MAELYS_DATALOG_EXPLAIN_TRUE) {
        const maelys_datalog_explanation_t *e = structured_payload(p);
        out->found = e->found; out->truncated = e->truncated;
        out->step_count = e->step_count; out->premise_count = e->premise_count;
    } else {
        const maelys_datalog_why_false_explanation_t *e = maelys_datalog_why_false_workspace_view(structured_payload(p));
        out->false_status = e->status; out->false_summary = e->summary;
        out->query_origin = e->query_origin; out->limit_hits = e->limit_hits;
        out->candidate_rule_count = e->candidate_rule_count; out->substitution_count = e->substitution_count;
        out->diagnostic_count = e->diagnostic_count; out->filter_cost_units = e->filter_cost_units;
        out->truncated = e->status == MAELYS_DATALOG_WHY_FALSE_STATUS_TRUNCATED;
        out->found = e->status == MAELYS_DATALOG_WHY_FALSE_STATUS_NOT_APPLICABLE;
        return (maelys_datalog_status_t)maelys_datalog_export_fact(p->owner->owner->inputs->prepared, &p->owner->owner->inputs->symbols, &e->query, &out->query);
    }
    return MAELYS_DATALOG_STATUS_OK;
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_step(
    const maelys_datalog_prepared_explanation_t *p, size_t index, maelys_datalog_explanation_step_view_t *out) {
    maelys_datalog_status_t rc = structured_valid(p, out, sizeof(*out)); if (rc) return rc;
    if (p->kind != MAELYS_DATALOG_EXPLAIN_TRUE) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_explanation_t *e = structured_payload(p);
    if (index >= e->step_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    const maelys_datalog_explanation_step_t *v = &e->steps[index];
    memset(out, 0, sizeof(*out)); out->rule_id = v->rule_id;
    out->premise_begin = v->premise_begin; out->premise_count = v->premise_count;
    return (maelys_datalog_status_t)maelys_datalog_export_fact(p->owner->owner->inputs->prepared, &p->owner->owner->inputs->symbols, &v->derived_fact, &out->fact);
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_premise(
    const maelys_datalog_prepared_explanation_t *p, size_t index, maelys_datalog_explanation_premise_view_t *out) {
    maelys_datalog_status_t rc = structured_valid(p, out, sizeof(*out)); if (rc) return rc;
    if (p->kind != MAELYS_DATALOG_EXPLAIN_TRUE) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_explanation_t *e = structured_payload(p);
    if (index >= e->premise_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    const maelys_datalog_explanation_premise_t *v = &e->premises[index];
    const maelys_datalog_internal_ruleset_t *r = p->owner->owner->inputs->prepared;
    const maelys_datalog_symbol_table_t *symbols = &p->owner->owner->inputs->symbols;
    memset(out, 0, sizeof(*out)); out->kind = v->kind; out->origin = v->origin;
    out->body_index = v->body_index; out->parent_step = v->parent_step; out->op = (maelys_datalog_ir_comparison_t)v->op;
    if (maelys_datalog_premise_is_aggregate(v->kind)) {
        maelys_datalog_internal_fact_t fact = {0}; fact.predicate_id = v->as.count.pattern.predicate_id; fact.arity = v->as.count.pattern.arity;
        fact = v->as.count.pattern;
        out->projected_variable = v->as.count.projected_variable; out->aggregate_value = v->as.count.value;
        return (maelys_datalog_status_t)maelys_datalog_export_ir_atom(r, symbols, MAELYS_DATALOG_FACT_ATOM_REF(&fact), &out->atom);
    }
    switch (v->kind) {
    case MAELYS_DATALOG_EXPLANATION_PREMISE_POSITIVE_FACT:
    case MAELYS_DATALOG_EXPLANATION_PREMISE_NEGATED_ABSENCE:
        return (maelys_datalog_status_t)maelys_datalog_export_ir_atom(r, symbols, MAELYS_DATALOG_FACT_ATOM_REF(&v->as.fact), &out->atom);
    case MAELYS_DATALOG_EXPLANATION_PREMISE_COMPARISON_TRUE:
        rc = export_value(symbols, &v->as.comparison.lhs, &out->lhs);
        return rc ? rc : export_value(symbols, &v->as.comparison.rhs, &out->rhs);
    case MAELYS_DATALOG_EXPLANATION_PREMISE_FILTER_TRUE:
        out->filter_program_index = v->as.filter.program_index; out->filter_kind = v->as.filter.filter_kind;
        return export_value(symbols, &v->as.filter.value, &out->filter_value);
    default: return MAELYS_DATALOG_STATUS_INVALID_STATE;
    }
}
maelys_datalog_status_t maelys_datalog_prepared_explanation_obstacle(
    const maelys_datalog_prepared_explanation_t *p, size_t index, maelys_datalog_explanation_obstacle_view_t *out) {
    maelys_datalog_status_t rc = structured_valid(p, out, sizeof(*out)); if (rc) return rc;
    if (p->kind != MAELYS_DATALOG_EXPLAIN_FALSE) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_why_false_explanation_t *e = maelys_datalog_why_false_workspace_view(structured_payload(p));
    if (index >= e->diagnostic_count) return MAELYS_DATALOG_STATUS_NOT_FOUND;
    const maelys_datalog_why_false_diagnostic_t *v = &e->diagnostics[index];
    const maelys_datalog_internal_ruleset_t *r = p->owner->owner->inputs->prepared;
    const maelys_datalog_symbol_table_t *symbols = &p->owner->owner->inputs->symbols;
    memset(out, 0, sizeof(*out)); out->rule_id = v->rule_id; out->depth = v->depth;
    rc = (maelys_datalog_status_t)maelys_datalog_export_fact(r, symbols, &v->target_fact, &out->target);
    if (rc) return rc;
    out->bound_variable_mask = v->bound_variable_mask;
    for (size_t i = 0; i < MAELYS_DATALOG_IR_MAX_VARIABLES; ++i)
        if (v->bound_variable_mask & (UINT32_C(1) << i)) { rc = export_value(symbols, &v->substitution[i], &out->substitution[i]); if (rc) return rc; }
    out->support_count = v->support_count;
    for (size_t i = 0; i < v->support_count; ++i) {
        out->supports[i].body_index = v->supports[i].body_index; out->supports[i].origin = v->supports[i].origin;
        rc = (maelys_datalog_status_t)maelys_datalog_export_fact(r, symbols, &v->supports[i].fact, &out->supports[i].fact); if (rc) return rc;
    }
    const maelys_datalog_why_false_obstacle_t *o = &v->obstacle;
    out->obstacle_kind = o->kind; out->obstacle_origin = o->origin; out->body_index = o->body_index;
    out->unbound_term_mask = o->pattern.unbound_term_mask; out->op = (maelys_datalog_ir_comparison_t)o->op;
    if (o->kind == MAELYS_DATALOG_WHY_FALSE_OBSTACLE_COMPARISON_FALSE) {
        rc = export_value(symbols, &o->lhs, &out->lhs); return rc ? rc : export_value(symbols, &o->rhs, &out->rhs);
    }
    if (o->kind == MAELYS_DATALOG_WHY_FALSE_OBSTACLE_FILTER_FALSE) {
        out->filter_program_index = o->filter_program_index; out->filter_kind = o->filter_kind;
        return export_value(symbols, &o->filter_value, &out->filter_value);
    }
    if (o->kind >= MAELYS_DATALOG_WHY_FALSE_OBSTACLE_COUNT_MISMATCH &&
        o->kind <= MAELYS_DATALOG_WHY_FALSE_OBSTACLE_SUM_MISMATCH) {
        rc = export_value(symbols, &o->lhs, &out->lhs); if (rc) return rc;
        rc = export_value(symbols, &o->rhs, &out->rhs); if (rc) return rc;
    }
    maelys_datalog_internal_fact_t fact = {0}; fact.predicate_id = o->pattern.predicate_id; fact.arity = o->pattern.arity;
    for (size_t i = 0; i < fact.arity; ++i)
        maelys_datalog_fact_set_term(&fact, i, o->pattern.terms[i]);
    return (maelys_datalog_status_t)maelys_datalog_export_ir_atom(r, symbols, MAELYS_DATALOG_FACT_ATOM_REF(&fact), &out->pattern);
}
maelys_datalog_status_t maelys_datalog_result_filter_statistics(
    const maelys_datalog_result_t *result, maelys_datalog_filter_statistics_t *out) {
    if (!result || !out) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!result->owner || result->owner->busy || result->owner->active != result) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (!result->owner->reference_backend) return MAELYS_DATALOG_STATUS_UNSUPPORTED;
    return (maelys_datalog_status_t)maelys_datalog_solve_result_filter_statistics(result->state, out);
}

maelys_datalog_status_t maelys_datalog_session_config_set_context(
    maelys_datalog_session_config_t *c, maelys_datalog_context_t *context, const char *name) {
    if (!c || !context || (name && !name[0])) return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    if (!maelys_datalog_context_is_sealed(context)) return MAELYS_DATALOG_STATUS_INVALID_STATE;
    if (name && strlen(name) >= sizeof(c->context_backend_name)) return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
    if (!maelys_datalog_context_backend(context, name))
        return maelys_datalog_context_backend_v6(context, name)
            ? MAELYS_DATALOG_STATUS_UNSUPPORTED : MAELYS_DATALOG_STATUS_NOT_FOUND;
    maelys_datalog_context_retain(context);
    maelys_datalog_context_release(c->context);
    c->context = context; c->custom_backend = 0; c->use_v6 = 0;
    c->transaction_solve = NULL;
    strcpy(c->context_backend_name, name ? name : "");
    return MAELYS_DATALOG_STATUS_OK;
}

/* Creation-only resource normalization and arena ownership. */
#include "src/runtime/maelys_datalog_resources.inc"
#include "src/runtime/maelys_datalog_inputs.inc"
