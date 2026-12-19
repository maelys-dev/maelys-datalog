#include "src/core/maelys_datalog_prepared_session.h"

#include "common/maelys_sha256.h"
#include "src/core/maelys_datalog_prepared_session_internal.h"
#include "src/core/maelys_datalog_solver_internal.h"
#include "src/core/maelys_datalog_sort_internal.h"
#include "src/core/maelys_datalog_pipeline_testing.h"
#include "src/registry/maelys_datalog_modules_internal.h"

#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

static void input_message(char *out, size_t capacity, const char *format, ...) {
    if (!out || !capacity) return;
    va_list args;
    va_start(args, format);
    vsnprintf(out, capacity, format, args);
    va_end(args);
}

#ifdef MAELYS_TESTING
_Thread_local maelys_datalog_pipeline_counts_t maelys_datalog_pipeline_counts;
#endif

static int symbol_pointer_cmp(const void *lhs, const void *rhs) {
    const char *const left = *(const char *const *)lhs;
    const char *const right = *(const char *const *)rhs;
    if (!left && !right) return 0;
    if (!left) return -1;
    if (!right) return 1;
    return strcmp(left, right);
}

MAELYS_DEFINE_SORT(sort_symbol_pointers, const char *, symbol_pointer_cmp)

static void input_capacity(maelys_datalog_diagnostic_t *diag,
    maelys_datalog_limit_t kind, size_t observed, size_t limit) {
    if (!diag) return;
    diag->present |= MAELYS_DATALOG_DIAGNOSTIC_CAPACITY;
    diag->limit_kind = kind; diag->observed_count = observed; diag->limit = limit;
}

static maelys_result_t collect_input_symbols(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts,
    size_t fact_count,
    size_t *out_count, char *message, size_t message_capacity,
    maelys_datalog_diagnostic_t *diagnostic) {
    if (!session || (!facts && fact_count > 0u) || !out_count) {
        return MAELYS_ERR_INVALID_ARGUMENT;
    }
    size_t count = 0u;
    for (size_t i = 0u; i < fact_count; i++) {
        const maelys_datalog_fact_t *fact = &facts[i];
        if (!fact->predicate || fact->arity > MAELYS_DATALOG_MAX_TERMS) {
            input_message(message, message_capacity,
                          "Invalid fact at index %zu: missing predicate or arity exceeds %u.",
                          i, MAELYS_DATALOG_MAX_TERMS);
            return MAELYS_ERR_INVALID_ARGUMENT;
        }
        for (size_t j = 0u; j < fact->arity; j++) {
            const maelys_datalog_value_t *term = &fact->terms[j];
            switch (term->kind) {
                case MAELYS_DATALOG_VALUE_SYMBOL:
                    if (!term->as.symbol || count >= MAELYS_DATALOG_MAX_INPUT_SYMBOLS) {
                        input_message(message, message_capacity,
                                      "Invalid fact at index %zu (%.63s), term %zu: %s.",
                                      i, fact->predicate, j,
                                      term->as.symbol ? "input symbol capacity exceeded" : "NULL symbol");
                        return term->as.symbol
                            ? MAELYS_ERR_PAYLOAD_TOO_LARGE
                            : MAELYS_ERR_INVALID_ARGUMENT;
                    }
                    if (strnlen(term->as.symbol, MAELYS_DATALOG_MAX_STRING_BYTES + 1u) >
                        MAELYS_DATALOG_MAX_STRING_BYTES) {
                        input_message(message, message_capacity,
                                      "Invalid fact at index %zu (%.63s), term %zu: symbol exceeds %u bytes.",
                                      i, fact->predicate, j, MAELYS_DATALOG_MAX_STRING_BYTES);
                        input_capacity(diagnostic, MAELYS_DATALOG_LIMIT_MAX_STRING_BYTES,
                            MAELYS_DATALOG_MAX_STRING_BYTES + 1u, MAELYS_DATALOG_MAX_STRING_BYTES);
                        return MAELYS_ERR_PAYLOAD_TOO_LARGE;
                    }
                    session->symbol_inputs[count++] = term->as.symbol;
                    break;
                case MAELYS_DATALOG_VALUE_INTEGER:
                case MAELYS_DATALOG_VALUE_BOOLEAN:
                    break;
                default:
                    input_message(message, message_capacity,
                                  "Invalid fact at index %zu (%.63s), term %zu: unsupported value kind %d.",
                                  i, fact->predicate, j, (int)term->kind);
                    return MAELYS_ERR_INVALID_FIELD;
            }
        }
    }
    *out_count = count;
    return MAELYS_OK;
}

static maelys_result_t intern_input_symbols(
    maelys_datalog_internal_prepared_session_t *session,
    size_t count, const maelys_datalog_fact_t *facts, size_t fact_count,
    char *message, size_t message_capacity, maelys_datalog_diagnostic_t *diagnostic) {
    if (!session || count > MAELYS_DATALOG_MAX_INPUT_SYMBOLS) {
        return MAELYS_ERR_INVALID_ARGUMENT;
    }
    if (count > 1u) {
        sort_symbol_pointers(session->symbol_inputs, count);
    }
    const char *previous = NULL;
    for (size_t i = 0u; i < count; i++) {
        const char *text = session->symbol_inputs[i];
        if (previous && strcmp(previous, text) == 0) continue;
        maelys_datalog_symbol_id_t id = MAELYS_DATALOG_SYMBOL_ID_INVALID;
        if (session->symbol_capacity != MAELYS_DATALOG_MAX_SYMBOLS ||
            session->text_capacity != MAELYS_DATALOG_STRING_POOL_BYTES) {
            int found = 0;
            maelys_result_t lookup = maelys_datalog_symbol_lookup_readonly(
                &session->symbols, text, strlen(text), &id, &found);
            if (lookup) return lookup;
            if (!found && (session->symbols.count >= session->symbol_capacity ||
                           strlen(text) + 1u > session->text_capacity - session->symbols.used)) {
                int symbol_limit = session->symbols.count >= session->symbol_capacity;
                session->quota_field = symbol_limit ? "symbols" : "text_bytes";
                session->quota_observed = symbol_limit ? session->symbols.count + 1u
                    : session->symbols.used + strlen(text) + 1u;
                session->quota_limit = symbol_limit ? session->symbol_capacity : session->text_capacity;
                input_message(message, message_capacity,
                    "Session %s capacity exceeded (symbols=%zu, text_bytes=%zu).",
                    session->symbols.count >= session->symbol_capacity ? "symbols" : "text_bytes",
                    session->symbol_capacity, session->text_capacity);
                return MAELYS_ERR_PAYLOAD_TOO_LARGE;
            }
        }
        maelys_result_t rc = maelys_datalog_symbol_intern(
            &session->symbols, text, strlen(text), &id);
        if (rc != MAELYS_OK) {
            /* Sorting makes IDs deterministic; locate the original occurrence
             * only on failure, without exposing symbol contents in diagnostics. */
            const char *reason = "symbol interning failed";
            size_t bound = 0u;
            if (session->symbols.count >= MAELYS_DATALOG_MAX_SYMBOLS) {
                reason = "symbol count limit";
                bound = MAELYS_DATALOG_MAX_SYMBOLS;
                input_capacity(diagnostic, MAELYS_DATALOG_LIMIT_MAX_SYMBOLS,
                    session->symbols.count + 1u, bound);
            } else if (strlen(text) + 1u >
                       sizeof(session->symbols.storage) - session->symbols.used) {
                reason = "symbol storage byte limit";
                bound = sizeof(session->symbols.storage);
                input_capacity(diagnostic, MAELYS_DATALOG_LIMIT_STRING_POOL_BYTES,
                    session->symbols.used + strlen(text) + 1u, bound);
            }
            for (size_t f = 0u; f < fact_count; ++f) {
                for (size_t t = 0u; t < facts[f].arity; ++t) {
                    if (facts[f].terms[t].kind == MAELYS_DATALOG_VALUE_SYMBOL &&
                        strcmp(facts[f].terms[t].as.symbol, text) == 0) {
                        input_message(message, message_capacity,
                                      "Invalid fact at index %zu (%.63s), term %zu: %s (%zu).",
                                      f, facts[f].predicate, t, reason, bound);
                        return rc;
                    }
                }
            }
            return rc;
        }
        previous = text;
    }
    return MAELYS_OK;
}

static maelys_result_t materialize_input_fact(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *input) {
    if (!session || !input || !input->predicate ||
        input->arity > MAELYS_DATALOG_MAX_TERMS) {
        return MAELYS_ERR_INVALID_ARGUMENT;
    }
    maelys_datalog_internal_term_t terms[MAELYS_DATALOG_MAX_TERMS];
    memset(terms, 0, sizeof(terms));
    for (size_t i = 0u; i < input->arity; i++) {
        const maelys_datalog_value_t *source = &input->terms[i];
        terms[i].kind = (maelys_datalog_internal_term_kind_t)source->kind;
        switch (source->kind) {
            case MAELYS_DATALOG_VALUE_SYMBOL: {
                int found = 0;
                maelys_datalog_symbol_id_t id = MAELYS_DATALOG_SYMBOL_ID_INVALID;
                maelys_result_t rc = maelys_datalog_symbol_lookup_readonly(
                    &session->symbols,
                    source->as.symbol,
                    strlen(source->as.symbol),
                    &id,
                    &found);
                if (rc != MAELYS_OK) return rc;
                if (!found) return MAELYS_ERR_INTERNAL;
                terms[i].as.symbol = id;
                break;
            }
            case MAELYS_DATALOG_VALUE_INTEGER:
                terms[i].as.integer = source->as.integer;
                break;
            case MAELYS_DATALOG_VALUE_BOOLEAN:
                terms[i].as.boolean = source->as.boolean ? 1 : 0;
                break;
            default:
                return MAELYS_ERR_INVALID_FIELD;
        }
    }
    return maelys_datalog_edb_add_fact_indexed(
        &session->edb, input->predicate, terms, input->arity, session->fact_index);
}

static maelys_result_t reset_transaction_state(
    maelys_datalog_internal_prepared_session_t *session, int rejected) {
    if (!session) return MAELYS_ERR_INVALID_ARGUMENT;
    const maelys_datalog_symbol_table_t *base = &session->prepared->symbols;
    if (rejected || (base->used == sizeof(base->storage) &&
                     base->count == MAELYS_DATALOG_MAX_SYMBOLS)) {
        /* Rejection restores inactive tails too. When every entry/text byte
         * is live, one copy avoids splitting the same full payload in three. */
        session->symbols = *base;
    } else {
        /* Only these prefixes are live. Copy the whole index: buckets beyond
         * count are meaningful, including empty slots and wrapped collisions. */
        memcpy(session->symbols.storage, base->storage, base->used);
        memcpy(session->symbols.entries, base->entries,
               base->count * sizeof(base->entries[0]));
        memcpy(session->symbols.index, base->index, sizeof(base->index));
        session->symbols.used = base->used;
        session->symbols.count = base->count;
    }
    /* Only fact_count entries are live. Insertion initializes each whole fact;
     * collecting symbols writes every pointer before the sort reads it. */
#ifdef MAELYS_DATALOG_PROFILE_SMALL
    /* The pool, registry, symbol storage and resolved limits belong to
     * the session. Clear only transaction-local state and counts. */
    maelys_datalog_edb_clear(&session->edb);
    return MAELYS_OK;
#else
    return maelys_datalog_edb_init(
        &session->edb,
        session->fact_pool,
        session->pool_capacity,
        &session->symbols,
        &session->prepared->registry);
#endif
}

static maelys_result_t reject_transaction(
    maelys_datalog_internal_prepared_session_t *session,
    maelys_result_t rejection) {
    /* Preserve the canonical rejected state, including partially collected
     * borrowed pointers. Full payload clearing is confined to failure paths. */
    memset(session->fact_pool, 0, session->pool_capacity * sizeof(*session->fact_pool));
    memset(session->symbol_inputs, 0, session->scratch_bytes);
    maelys_result_t reset = reset_transaction_state(session, 1);
    return reset == MAELYS_OK ? rejection : reset;
}

size_t maelys_datalog_prepared_session_storage_bytes(size_t input, size_t pool) {
    /* Both arguments have already been checked against the build ceiling. */
    size_t scratch = input * MAELYS_DATALOG_MAX_TERMS * sizeof(const char *);
    if (scratch < sizeof(maelys_datalog_edb_insert_index_t))
        scratch = sizeof(maelys_datalog_edb_insert_index_t);
    return sizeof(maelys_datalog_internal_prepared_session_t) +
        pool * sizeof(maelys_datalog_internal_fact_t) + scratch;
}
maelys_result_t maelys_datalog_prepared_session_init_sized(
    void *storage, const maelys_datalog_internal_ruleset_t *ruleset,
    size_t input, size_t pool, size_t symbols, size_t text,
    maelys_datalog_internal_solve_result_t *workspace,
    maelys_datalog_internal_prepared_session_t **out) {
    maelys_datalog_internal_prepared_session_t *session = storage;
    memset(session, 0, sizeof(*session));
    session->prepared = ruleset;
    session->input_capacity = input;
    session->pool_capacity = pool;
    session->symbol_capacity = symbols;
    session->text_capacity = text;
    session->fact_pool = (void *)(session + 1);
    session->symbol_inputs = (void *)(session->fact_pool + pool);
    session->fact_index = (void *)session->symbol_inputs;
    session->scratch_bytes = maelys_datalog_prepared_session_storage_bytes(input, pool) -
        sizeof(*session) - pool * sizeof(*session->fact_pool);
    session->symbols = ruleset->symbols;
    session->result_workspace = workspace;
    maelys_result_t rc = maelys_datalog_edb_init(&session->edb, session->fact_pool,
        pool, &session->symbols, &ruleset->registry);
    if (rc) return rc;
    maelys_datalog_context_retain(ruleset->modules);
    *out = session;
    MAELYS_DATALOG_COUNT_PIPELINE(preparations);
    return MAELYS_OK;
}
static maelys_result_t create_session(
    const maelys_datalog_internal_ruleset_t *ruleset,
    maelys_datalog_internal_prepared_session_t **out_session, int borrow) {
    if (out_session) *out_session = NULL;
    if (!ruleset || !out_session) return MAELYS_ERR_INVALID_ARGUMENT;
    if (!ruleset->loaded || !maelys_sha256_hex_is_lowercase(ruleset->sha256))
        return MAELYS_ERR_INVALID_STATE;
    size_t state_bytes = maelys_datalog_prepared_session_storage_bytes(
        MAELYS_DATALOG_MAX_EDB_FACTS, MAELYS_DATALOG_MAX_EDB_FACTS);
    /* init_sized initializes metadata and the dictionary. Payload slots are
     * written before use; do not zero the entire allocation a second time. */
    void *storage = malloc(state_bytes + (borrow ? 0 : sizeof(*ruleset)));
    if (!storage) return MAELYS_ERR_INTERNAL;
    maelys_datalog_internal_solve_result_t *workspace =
        maelys_datalog_solve_workspace_create_borrowing_inputs();
    if (!workspace) { free(storage); return MAELYS_ERR_INTERNAL; }
    if (!borrow) {
        maelys_datalog_internal_ruleset_t *copy = (void *)((unsigned char *)storage + state_bytes);
        *copy = *ruleset;
        ruleset = copy;
    }
    maelys_result_t rc = maelys_datalog_prepared_session_init_sized(storage, ruleset,
        MAELYS_DATALOG_MAX_EDB_FACTS, MAELYS_DATALOG_MAX_EDB_FACTS,
        MAELYS_DATALOG_MAX_SYMBOLS, MAELYS_DATALOG_STRING_POOL_BYTES, workspace, out_session);
    if (rc) { maelys_datalog_solve_workspace_destroy(workspace); free(storage); return rc; }
    (*out_session)->owns_storage = 1;
    return MAELYS_OK;
}

maelys_result_t maelys_datalog_prepared_session_create(
    const maelys_datalog_internal_ruleset_t *ruleset,
    maelys_datalog_internal_prepared_session_t **out) {
    return create_session(ruleset, out, 0);
}

maelys_result_t maelys_datalog_prepared_session_borrow(
    const maelys_datalog_internal_ruleset_t *ruleset,
    maelys_datalog_internal_prepared_session_t **out) {
    return create_session(ruleset, out, 1);
}

maelys_result_t maelys_datalog_prepared_session_destroy(
    maelys_datalog_internal_prepared_session_t *session) {
    if (!session) return MAELYS_ERR_INVALID_ARGUMENT;
    if (session->active_result) return MAELYS_ERR_INVALID_STATE;
    maelys_datalog_context_release(session->prepared->modules);
    if (session->owns_storage) {
        maelys_datalog_solve_workspace_destroy(session->result_workspace);
        free(session);
    }
    return MAELYS_OK;
}

maelys_result_t maelys_datalog_prepared_session_solve(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts,
    size_t fact_count,
    maelys_datalog_internal_solve_result_t **out_result) {
    return maelys_datalog_prepared_session_solve_ex(
        session, facts, fact_count, out_result, NULL);
}

maelys_result_t maelys_datalog_check_input_predicate(
    const maelys_datalog_predicate_registry_t *registry,
    const maelys_datalog_fact_t *fact, size_t index,
    maelys_datalog_predicate_id_t *pid, char *message, size_t message_capacity) {
    *pid = MAELYS_DATALOG_MAX_PREDICATES;
    maelys_result_t rc = maelys_datalog_resolve_edb_predicate(
        registry, fact->predicate, fact->arity, pid);
    if (rc == MAELYS_OK) return rc;
    if (*pid == MAELYS_DATALOG_MAX_PREDICATES) {
        for (size_t i = 0u; i < registry->count; ++i) {
            if (strcmp(registry->defs[i].name, fact->predicate) == 0) {
                input_message(message, message_capacity,
                              "Invalid fact at index %zu: %.63s expects %zu arguments, received %zu.",
                              index, fact->predicate, registry->defs[i].arity, fact->arity);
                return rc;
            }
        }
        input_message(message, message_capacity,
                      "Invalid fact at index %zu: unknown predicate %.63s/%zu.",
                      index, fact->predicate, fact->arity);
    } else if (rc == MAELYS_ERR_FORBIDDEN) {
        input_message(message, message_capacity,
                      "Invalid fact at index %zu: %.63s is a policy-fact predicate; runtime input is forbidden.",
                      index, fact->predicate);
    } else {
        input_message(message, message_capacity,
                      "Invalid fact at index %zu: %.63s is not an EDB predicate.", index, fact->predicate);
    }
    return rc;
}

static void explain_fact_rejection(
    const maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *fact, size_t index,
    char *message, size_t message_capacity, maelys_datalog_diagnostic_t *diagnostic) {
    maelys_datalog_predicate_id_t pid;
    if (maelys_datalog_check_input_predicate(&session->prepared->registry, fact,
                                           index, &pid, message, message_capacity))
        return;
    if (session->edb.fact_count >= MAELYS_DATALOG_MAX_EDB_FACTS) {
        if (diagnostic) {
            diagnostic->present |= MAELYS_DATALOG_DIAGNOSTIC_CAPACITY;
            diagnostic->limit_kind = MAELYS_DATALOG_LIMIT_MAX_EDB_FACTS;
            diagnostic->observed_count = session->edb.fact_count + 1u;
            diagnostic->limit = MAELYS_DATALOG_MAX_EDB_FACTS;
        }
        input_message(message, message_capacity,
                      "Invalid fact at index %zu (%.63s): EDB fact limit %u reached.",
                      index, fact->predicate, MAELYS_DATALOG_MAX_EDB_FACTS);
    } else if (session->edb.facts_per_pred[pid] >= MAELYS_DATALOG_RELATION_LIMIT(&session->edb, pid)) {
        if (diagnostic) {
            diagnostic->present |= MAELYS_DATALOG_DIAGNOSTIC_CAPACITY;
            diagnostic->limit_kind = MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED;
            diagnostic->observed_count = session->edb.facts_per_pred[pid] + 1u;
            diagnostic->limit = MAELYS_DATALOG_RELATION_LIMIT(&session->edb, pid);
            if (diagnostic->limit != MAELYS_DATALOG_MAX_FACTS_PER_PRED) {
                diagnostic->present |= MAELYS_DATALOG_DIAGNOSTIC_PREDICATE;
                snprintf(diagnostic->predicate, sizeof(diagnostic->predicate), "%s", fact->predicate);
                diagnostic->arity = fact->arity;
            }
        }
        input_message(message, message_capacity,
                      "Invalid fact at index %zu (%.63s): per-predicate fact limit %u reached.",
                      index, fact->predicate, MAELYS_DATALOG_RELATION_LIMIT(&session->edb, pid));
    } else {
        input_message(message, message_capacity,
                      "Invalid fact at index %zu (%.63s): input materialization failed.", index, fact->predicate);
    }
}

maelys_result_t maelys_datalog_prepared_session_materialize_inputs(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts,
    size_t fact_count) {
    return maelys_datalog_prepared_session_materialize_inputs_diagnosed(
        session, facts, fact_count, NULL, 0u);
}

maelys_result_t maelys_datalog_prepared_session_materialize_inputs_diagnosed(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts, size_t fact_count,
    char *message, size_t message_capacity) {
    return maelys_datalog_prepared_session_materialize_inputs_diagnosed_capacity(
        session, facts, fact_count, message, message_capacity, NULL);
}

maelys_result_t maelys_datalog_prepared_session_materialize_inputs_diagnosed_capacity(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts, size_t fact_count,
    char *message, size_t message_capacity, maelys_datalog_diagnostic_t *diagnostic) {
    if (message && message_capacity) message[0] = '\0';
    if (!session || (!facts && fact_count > 0u)) {
        return MAELYS_ERR_INVALID_ARGUMENT;
    }
    if (session->active_result) return MAELYS_ERR_INVALID_STATE;
    if (fact_count > session->input_capacity) {
        input_message(message, message_capacity,
                      "Input batch contains %zu facts; session input_facts limit is %zu (before deduplication).",
                      fact_count, session->input_capacity);
        return MAELYS_ERR_PAYLOAD_TOO_LARGE;
    }

    session->quota_field = NULL;
    MAELYS_DATALOG_COUNT_PIPELINE(materializations);
    /* Reset only mutable transaction state. The parsed rules, registry,
     * strata and prepared identity are reused without another ruleset copy. */
    maelys_result_t rc = reset_transaction_state(session, 0);
    if (rc != MAELYS_OK) return rc;

    size_t symbol_count = 0u;
    rc = collect_input_symbols(session, facts, fact_count, &symbol_count, message, message_capacity, diagnostic);
    if (rc != MAELYS_OK) return reject_transaction(session, rc);
    rc = intern_input_symbols(session, symbol_count, facts, fact_count, message, message_capacity, diagnostic);
    if (rc != MAELYS_OK) return reject_transaction(session, rc);
    /* Drop every borrowed pointer and initialize the whole overlapping index,
     * even for integer-only batches following an indexed transaction. The
     * unused pointer tail never needs clearing; neither phase reads it. */
    size_t scratch_bytes = symbol_count * sizeof(session->symbol_inputs[0]);
    if (scratch_bytes < sizeof(*session->fact_index))
        scratch_bytes = sizeof(*session->fact_index);
    memset(session->symbol_inputs, 0, scratch_bytes);
    for (size_t i = 0u; i < fact_count; i++) {
        rc = materialize_input_fact(session, &facts[i]);
        if (rc != MAELYS_OK) {
            explain_fact_rejection(session, &facts[i], i, message, message_capacity, diagnostic);
            return reject_transaction(session, rc);
        }
    }
    rc = maelys_datalog_edb_finalize(&session->edb);
    if (rc != MAELYS_OK) {
        input_message(message, message_capacity, "Input batch finalization failed (status %d).", (int)rc);
        return reject_transaction(session, rc);
    }
    return MAELYS_OK;
}

maelys_result_t maelys_datalog_prepared_session_materialize_retained(
    maelys_datalog_internal_prepared_session_t *s,
    const maelys_datalog_internal_fact_t *facts, size_t count,
    const maelys_datalog_symbol_table_t *vocabulary, maelys_datalog_symbol_id_t *map) {
    return maelys_datalog_prepared_session_materialize_retained_diagnosed(
        s, facts, count, vocabulary, map, NULL);
}

maelys_result_t maelys_datalog_prepared_session_materialize_retained_diagnosed(
    maelys_datalog_internal_prepared_session_t *s,
    const maelys_datalog_internal_fact_t *facts, size_t count,
    const maelys_datalog_symbol_table_t *vocabulary, maelys_datalog_symbol_id_t *map,
    maelys_datalog_diagnostic_t *diagnostic) {
    if (!s || !vocabulary || !map || (!facts && count)) return MAELYS_ERR_INVALID_ARGUMENT;
    if (s->active_result) return MAELYS_ERR_INVALID_STATE;
    if (count > s->input_capacity || count > s->pool_capacity) return MAELYS_ERR_PAYLOAD_TOO_LARGE;
    s->quota_field = NULL;
    MAELYS_DATALOG_COUNT_PIPELINE(materializations);
    maelys_result_t rc = reset_transaction_state(s, 0);
    if (rc) return rc;
    memset(map, 0, MAELYS_DATALOG_MAX_SYMBOLS * sizeof(*map));
    size_t symbols = 0;
    for (size_t i=0;i<count;++i) for (size_t t=0;t<facts[i].arity;++t) {
        if (maelys_datalog_fact_kind(&facts[i], t) != MAELYS_DATALOG_TERM_SYMBOL) continue;
        maelys_datalog_symbol_id_t id = maelys_datalog_fact_symbol(&facts[i], t);
        if (!maelys_datalog_symbol_id_is_valid(vocabulary,id))
            return reject_transaction(s,MAELYS_ERR_INVALID_STATE);
        if (!map[id-1u]) {
            map[id-1u]=1;
            s->symbol_inputs[symbols++]=maelys_datalog_symbol_text(vocabulary,id);
        }
    }
    rc=intern_input_symbols(s,symbols,NULL,0,NULL,0,NULL);
    if (rc) return reject_transaction(s,rc);
    for (size_t i=0;i<vocabulary->count;++i) if (map[i]) {
        int found=0;
        const char *text=maelys_datalog_symbol_text(vocabulary,(maelys_datalog_symbol_id_t)(i+1));
        rc=maelys_datalog_symbol_lookup_readonly(&s->symbols,text,strlen(text),&map[i],&found);
        if (rc || !found) return reject_transaction(s,MAELYS_ERR_INVALID_STATE);
    }
    for (size_t i=0;i<count;++i) {
        const maelys_datalog_internal_fact_t *in=&facts[i];
        maelys_datalog_predicate_id_t id = in->predicate_id;
        if (id >= MAELYS_DATALOG_MAX_PREDICATES)
            return reject_transaction(s, MAELYS_ERR_PAYLOAD_TOO_LARGE);
        const unsigned limit = MAELYS_DATALOG_RELATION_LIMIT(&s->edb, id);
        if (++s->edb.facts_per_pred[id] > limit) {
            if (diagnostic && limit != MAELYS_DATALOG_MAX_FACTS_PER_PRED) {
                const maelys_datalog_predicate_entry_t *entry = &s->prepared->registry.defs[id];
                diagnostic->present |= MAELYS_DATALOG_DIAGNOSTIC_CAPACITY |
                                       MAELYS_DATALOG_DIAGNOSTIC_PREDICATE;
                diagnostic->limit_kind = MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED;
                diagnostic->limit = limit;
                diagnostic->observed_count = s->edb.facts_per_pred[id];
                snprintf(diagnostic->predicate, sizeof(diagnostic->predicate), "%s", entry->name);
                diagnostic->arity = entry->arity;
            }
            return reject_transaction(s, MAELYS_ERR_PAYLOAD_TOO_LARGE);
        }
        s->fact_pool[i]=*in;
        for (size_t t=0;t<in->arity;++t)
            if (maelys_datalog_fact_kind(in, t)==MAELYS_DATALOG_TERM_SYMBOL)
                maelys_datalog_fact_set_symbol(&s->fact_pool[i], t, map[maelys_datalog_fact_symbol(in, t)-1u]);
    }
    s->edb.fact_count=count;
    s->edb.fact_set.count=count;
    s->edb.fact_set.sorted=0; /* Remapping canonical IDs may change order. */
    rc=maelys_datalog_edb_finalize(&s->edb);
    return rc ? reject_transaction(s,rc) : MAELYS_OK;
}

maelys_result_t maelys_datalog_prepared_session_solve_ex(
    maelys_datalog_internal_prepared_session_t *session,
    const maelys_datalog_fact_t *facts, size_t fact_count,
    maelys_datalog_internal_solve_result_t **out_result, maelys_datalog_internal_solve_diagnostic_t *out_diag) {
    if (out_result) *out_result = NULL;
    if (!out_result) return MAELYS_ERR_INVALID_ARGUMENT;
    maelys_result_t rc = maelys_datalog_prepared_session_materialize_inputs(session, facts, fact_count);
    if (rc != MAELYS_OK) return rc;
    return maelys_datalog_prepared_session_solve_materialized_ex(session, out_result, out_diag, NULL);
}

maelys_result_t maelys_datalog_prepared_session_solve_materialized_ex(
    maelys_datalog_internal_prepared_session_t *session,
    maelys_datalog_internal_solve_result_t **out_result, maelys_datalog_internal_solve_diagnostic_t *out_diag,
    maelys_datalog_diagnostic_t *public_diag) {
    if (out_result) *out_result = NULL;
    if (!session || !out_result) return MAELYS_ERR_INVALID_ARGUMENT;
    if (session->active_result || !session->edb.immutable) return MAELYS_ERR_INVALID_STATE;
    maelys_result_t rc = maelys_datalog_solve_reusing_workspace(
        session->prepared, &session->edb, session->result_workspace, out_result, out_diag);
    if (rc != MAELYS_OK) {
        /* Resolve rejected symbol IDs while this transaction's vocabulary still
         * exists. The subsequent rollback restores the prepared dictionary. */
        maelys_datalog_copy_solve_diagnostic(public_diag, out_diag, session->prepared, &session->symbols, rc);
        return reject_transaction(session, rc);
    }
    maelys_datalog_solve_result_set_release(
        *out_result,
        session,
        maelys_datalog_prepared_session_result_released);
    session->active_result = *out_result;
    return MAELYS_OK;
}

const char *maelys_datalog_prepared_session_fingerprint(
    const maelys_datalog_internal_prepared_session_t *session) {
    return session ? session->prepared->sha256 : NULL;
}

maelys_result_t maelys_datalog_prepared_session_lookup_symbol(
    const maelys_datalog_internal_prepared_session_t *session,
    const char *text,
    maelys_datalog_symbol_id_t *out_id,
    int *out_found) {
    if (!session || !text || !out_id || !out_found) {
        return MAELYS_ERR_INVALID_ARGUMENT;
    }
    if (!session->active_result) return MAELYS_ERR_INVALID_STATE;
    return maelys_datalog_symbol_lookup_readonly(
        &session->symbols, text, strlen(text), out_id, out_found);
}

void maelys_datalog_prepared_session_result_released(
    void *owner,
    maelys_datalog_internal_solve_result_t *result) {
    maelys_datalog_internal_prepared_session_t *session = owner;
    if (session && session->active_result == result) {
        session->active_result = NULL;
    }
}
