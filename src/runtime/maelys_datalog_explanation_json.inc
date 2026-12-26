/* SPDX-License-Identifier: MPL-2.0 */
/* Bounded JSON v1 projection of the public read-only views. Walk the same
 * immutable lease for size and output. No text parsing or backend callbacks. */
#include "common/maelys_utf8.h"

typedef struct {
    char *out;
    size_t length, capacity;
    maelys_datalog_status_t error;
    const maelys_datalog_context_t *modules;
} proof_writer;

static void proof_bytes(proof_writer *w, const char *s, size_t size) {
    if (w->error) return;
    if (size >= w->capacity - w->length) {
        w->error = MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
        return;
    }
    if (w->out) memcpy(w->out + w->length, s, size);
    w->length += size;
}

#define JSON_LITERAL(w, s) proof_bytes(w, s, sizeof(s) - 1)
static void proof_string(proof_writer *w, const char *s) {
    static const char hex[] = "0123456789abcdef";
    if (!s || !maelys_utf8_validate((const unsigned char *)s, strlen(s))) {
        w->error = MAELYS_DATALOG_STATUS_INVALID_FIELD;
        return;
    }
    JSON_LITERAL(w, "\"");
    for (; *s; ++s) {
        unsigned char c = (unsigned char)*s;
        if (c < 32) {
            char esc[] = {'\\', 'u', '0', '0', hex[c >> 4], hex[c & 15]};
            proof_bytes(w, esc, sizeof(esc));
        } else {
            if (c == '"' || c == '\\') JSON_LITERAL(w, "\\");
            proof_bytes(w, s, 1);
        }
    }
    JSON_LITERAL(w, "\"");
}

static void proof_number(proof_writer *w, uint64_t n) {
    char digits[20];
    size_t i = sizeof(digits);
    do {
        digits[--i] = (char)('0' + n % 10);
        n /= 10;
    } while (n);
    proof_bytes(w, digits + i, sizeof(digits) - i);
}

static void proof_boolean(proof_writer *w, int b) {
    if (b) JSON_LITERAL(w, "true");
    else JSON_LITERAL(w, "false");
}

static void proof_integer(proof_writer *w, int64_t n) {
    JSON_LITERAL(w, "{\"integer\":\"");
    if (n < 0) JSON_LITERAL(w, "-");
    proof_number(w, n < 0 ? UINT64_C(0) - (uint64_t)n : (uint64_t)n);
    JSON_LITERAL(w, "\"}");
}

static void proof_value(proof_writer *w, const maelys_datalog_value_t *v) {
    switch (v->kind) {
    case MAELYS_DATALOG_VALUE_SYMBOL: proof_string(w, v->as.symbol); break;
    case MAELYS_DATALOG_VALUE_INTEGER: proof_integer(w, v->as.integer); break;
    case MAELYS_DATALOG_VALUE_BOOLEAN: proof_boolean(w, v->as.boolean); break;
    default: w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
    }
}

static void proof_fact(proof_writer *w, const maelys_datalog_fact_t *f) {
    JSON_LITERAL(w, "{\"predicate\":"); proof_string(w, f->predicate);
    JSON_LITERAL(w, ",\"terms\":[");
    for (size_t i = 0; i < f->arity; ++i) {
        if (i) JSON_LITERAL(w, ",");
        proof_value(w, &f->terms[i]);
    }
    JSON_LITERAL(w, "]}");
}

static void proof_atom(proof_writer *w, const maelys_datalog_ir_atom_t *a) {
    JSON_LITERAL(w, "{\"predicate\":"); proof_string(w, a->predicate);
    JSON_LITERAL(w, ",\"terms\":[");
    for (size_t i = 0; i < a->arity; ++i) {
        if (i) JSON_LITERAL(w, ",");
        const maelys_datalog_ir_term_t *v = &a->terms[i];
        switch (v->kind) {
        case MAELYS_DATALOG_IR_SYMBOL: proof_string(w, v->as.symbol); break;
        case MAELYS_DATALOG_IR_INTEGER: proof_integer(w, v->as.integer); break;
        case MAELYS_DATALOG_IR_BOOLEAN: proof_boolean(w, v->as.boolean); break;
        case MAELYS_DATALOG_IR_VARIABLE:
            JSON_LITERAL(w, "{\"variable\":"); proof_number(w, v->as.variable);
            JSON_LITERAL(w, "}");
            break;
        default: w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
        }
    }
    JSON_LITERAL(w, "]}");
}

static void proof_origin(proof_writer *w, unsigned o) {
    switch (o) {
    case MAELYS_DATALOG_EXPLANATION_ORIGIN_POLICY_FACT: JSON_LITERAL(w, "\"policy-fact\""); break;
    case MAELYS_DATALOG_EXPLANATION_ORIGIN_EDB: JSON_LITERAL(w, "\"edb\""); break;
    case MAELYS_DATALOG_EXPLANATION_ORIGIN_IDB: JSON_LITERAL(w, "\"idb\""); break;
    case 0: case MAELYS_DATALOG_EXPLANATION_ORIGIN_NOT_APPLICABLE: JSON_LITERAL(w, "null"); break;
    default: w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
    }
}

static void proof_comparison(proof_writer *w, unsigned op, const maelys_datalog_value_t *lhs,
                             const maelys_datalog_value_t *rhs) {
    static const char *const ops[] = {NULL, "=", "!=", "<", "<=", ">", ">="};
    if (!op || op >= sizeof(ops) / sizeof(ops[0])) {
        w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
        return;
    }
    JSON_LITERAL(w, ",\"op\":"); proof_string(w, ops[op]);
    JSON_LITERAL(w, ",\"lhs\":"); proof_value(w, lhs);
    JSON_LITERAL(w, ",\"rhs\":"); proof_value(w, rhs);
}

static void proof_filter(proof_writer *w, unsigned kind, size_t index,
                         const maelys_datalog_value_t *value) {
    /* Kind numbers are slots in this program's catalog, including extensions. */
    const maelys_datalog_filter_definition_t *filter =
        maelys_datalog_filter_by_kind_in(w->modules, (maelys_datalog_filter_kind_t)kind);
    if (!filter) {
        w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
        return;
    }
    JSON_LITERAL(w, ",\"filterKind\":"); proof_string(w, filter->name);
    JSON_LITERAL(w, ",\"filterProgramIndex\":"); proof_number(w, index);
    JSON_LITERAL(w, ",\"filterValue\":"); proof_value(w, value);
}

static void proof_premise(proof_writer *w, const maelys_datalog_explanation_premise_view_t *v) {
    static const char *const names[] = {NULL, "positive", "negative-absence",
        "comparison-true", "filter-true", "count", "min", "max", "sum"};
    if (!v->kind || v->kind >= sizeof(names) / sizeof(names[0])) {
        w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
        return;
    }
    JSON_LITERAL(w, "{\"kind\":"); proof_string(w, names[v->kind]);
    JSON_LITERAL(w, ",\"bodyIndex\":"); proof_number(w, v->body_index);
    JSON_LITERAL(w, ",\"origin\":"); proof_origin(w, v->origin);
    JSON_LITERAL(w, ",\"parentStep\":");
    if (v->parent_step == MAELYS_DATALOG_EXPLANATION_NO_STEP) JSON_LITERAL(w, "null");
    else proof_number(w, v->parent_step);
    switch (v->kind) {
    case MAELYS_DATALOG_EXPLANATION_PREMISE_COMPARISON_TRUE:
        proof_comparison(w, v->op, &v->lhs, &v->rhs); break;
    case MAELYS_DATALOG_EXPLANATION_PREMISE_FILTER_TRUE:
        proof_filter(w, v->filter_kind, v->filter_program_index, &v->filter_value); break;
    default:
        JSON_LITERAL(w, ",\"atom\":"); proof_atom(w, &v->atom);
        if (v->kind >= MAELYS_DATALOG_EXPLANATION_PREMISE_COUNT) {
            JSON_LITERAL(w, ",\"projectedVariable\":"); proof_number(w, v->projected_variable);
            JSON_LITERAL(w, ",\"aggregateValue\":"); proof_integer(w, v->aggregate_value);
        }
    }
    JSON_LITERAL(w, "}");
}

static void proof_obstacle(proof_writer *w, const maelys_datalog_explanation_obstacle_view_t *v) {
    static const char *const names[] = {NULL, "positive-no-match", "negative-contradicted",
        "comparison-false", "recursive-no-base-support", "filter-false", "count-mismatch",
        "min-mismatch", "max-mismatch", "sum-mismatch", "min-empty", "max-empty"};
    if (!v->obstacle_kind || v->obstacle_kind >= sizeof(names) / sizeof(names[0])) {
        w->error = MAELYS_DATALOG_STATUS_INVALID_STATE;
        return;
    }
    JSON_LITERAL(w, "{\"kind\":"); proof_string(w, names[v->obstacle_kind]);
    JSON_LITERAL(w, ",\"ruleId\":"); proof_number(w, v->rule_id);
    JSON_LITERAL(w, ",\"depth\":"); proof_number(w, v->depth);
    JSON_LITERAL(w, ",\"target\":"); proof_fact(w, &v->target);
    JSON_LITERAL(w, ",\"bodyIndex\":"); proof_number(w, v->body_index);
    JSON_LITERAL(w, ",\"origin\":"); proof_origin(w, v->obstacle_origin);
    JSON_LITERAL(w, ",\"bindings\":[");
    int comma = 0;
    for (unsigned i = 0; i < MAELYS_DATALOG_IR_MAX_VARIABLES; ++i) {
        if (!(v->bound_variable_mask & (UINT32_C(1) << i))) continue;
        if (comma) JSON_LITERAL(w, ",");
        comma = 1;
        JSON_LITERAL(w, "{\"variable\":"); proof_number(w, i);
        JSON_LITERAL(w, ",\"value\":"); proof_value(w, &v->substitution[i]);
        JSON_LITERAL(w, "}");
    }
    JSON_LITERAL(w, "],\"supports\":[");
    for (size_t i = 0; i < v->support_count; ++i) {
        const maelys_datalog_explanation_support_view_t *s = &v->supports[i];
        if (i) JSON_LITERAL(w, ",");
        JSON_LITERAL(w, "{\"bodyIndex\":"); proof_number(w, s->body_index);
        JSON_LITERAL(w, ",\"origin\":"); proof_origin(w, s->origin);
        JSON_LITERAL(w, ",\"fact\":"); proof_fact(w, &s->fact);
        JSON_LITERAL(w, "}");
    }
    JSON_LITERAL(w, "]");
    switch (v->obstacle_kind) {
    case MAELYS_DATALOG_WHY_FALSE_OBSTACLE_COMPARISON_FALSE:
        proof_comparison(w, v->op, &v->lhs, &v->rhs); break;
    case MAELYS_DATALOG_WHY_FALSE_OBSTACLE_FILTER_FALSE:
        proof_filter(w, v->filter_kind, v->filter_program_index, &v->filter_value); break;
    default:
        JSON_LITERAL(w, ",\"unboundTermMask\":"); proof_number(w, v->unbound_term_mask);
        JSON_LITERAL(w, ",\"pattern\":"); proof_atom(w, &v->pattern);
        if (v->obstacle_kind >= MAELYS_DATALOG_WHY_FALSE_OBSTACLE_COUNT_MISMATCH &&
            v->obstacle_kind <= MAELYS_DATALOG_WHY_FALSE_OBSTACLE_SUM_MISMATCH) {
            JSON_LITERAL(w, ",\"observed\":"); proof_value(w, &v->lhs);
            JSON_LITERAL(w, ",\"expected\":"); proof_value(w, &v->rhs);
        }
    }
    JSON_LITERAL(w, "}");
}

static maelys_datalog_status_t proof_document(proof_writer *w,
        const maelys_datalog_prepared_explanation_t *p) {
    maelys_datalog_explanation_info_t info;
    maelys_datalog_status_t rc = maelys_datalog_prepared_explanation_info(p, &info);
    if (rc) return rc;
    int positive = info.kind == MAELYS_DATALOG_EXPLAIN_TRUE;
    JSON_LITERAL(w, "{\"schemaVersion\":1,\"kind\":");
    proof_string(w, positive ? "why-true" : "why-false");
    JSON_LITERAL(w, ",\"found\":"); proof_boolean(w, info.found);
    JSON_LITERAL(w, ",\"truncated\":"); proof_boolean(w, info.truncated);
    JSON_LITERAL(w, ",\"status\":");
    proof_string(w, info.truncated ? "truncated" : positive ?
        (info.found ? "complete" : "not-derived") : (info.found ? "not-applicable" : "complete"));
    if (positive) {
        JSON_LITERAL(w, ",\"steps\":[");
        for (size_t i = 0; i < info.step_count; ++i) {
            maelys_datalog_explanation_step_view_t step;
            rc = maelys_datalog_prepared_explanation_step(p, i, &step);
            if (rc) return rc;
            if (i) JSON_LITERAL(w, ",");
            JSON_LITERAL(w, "{\"ruleId\":"); proof_number(w, step.rule_id);
            JSON_LITERAL(w, ",\"fact\":"); proof_fact(w, &step.fact);
            JSON_LITERAL(w, ",\"premises\":[");
            for (size_t j = 0; j < step.premise_count; ++j) {
                maelys_datalog_explanation_premise_view_t v;
                rc = maelys_datalog_prepared_explanation_premise(p, step.premise_begin + j, &v);
                if (rc) return rc;
                if (j) JSON_LITERAL(w, ",");
                proof_premise(w, &v);
            }
            JSON_LITERAL(w, "]}");
        }
    } else {
        JSON_LITERAL(w, ",\"query\":"); proof_fact(w, &info.query);
        JSON_LITERAL(w, ",\"queryOrigin\":"); proof_origin(w, info.query_origin);
        JSON_LITERAL(w, ",\"summary\":");
        if (info.false_summary == MAELYS_DATALOG_WHY_FALSE_SUMMARY_NO_CANDIDATE_RULE)
            JSON_LITERAL(w, "\"no-candidate-rule\"");
        else JSON_LITERAL(w, "null");
        JSON_LITERAL(w, ",\"limitHits\":"); proof_number(w, info.limit_hits);
        JSON_LITERAL(w, ",\"candidateRuleCount\":"); proof_number(w, info.candidate_rule_count);
        JSON_LITERAL(w, ",\"substitutionCount\":"); proof_number(w, info.substitution_count);
        JSON_LITERAL(w, ",\"filterCostUnits\":"); proof_number(w, info.filter_cost_units);
        JSON_LITERAL(w, ",\"obstacles\":[");
        for (size_t i = 0; i < info.diagnostic_count; ++i) {
            maelys_datalog_explanation_obstacle_view_t v;
            rc = maelys_datalog_prepared_explanation_obstacle(p, i, &v);
            if (rc) return rc;
            if (i) JSON_LITERAL(w, ",");
            proof_obstacle(w, &v);
        }
    }
    JSON_LITERAL(w, "]}");
    return w->error;
}
#undef JSON_LITERAL

maelys_datalog_status_t maelys_datalog_prepared_explanation_write_json_v1(
    const maelys_datalog_prepared_explanation_t *p, char *text, size_t capacity, size_t *required) {
    maelys_datalog_status_t rc = structured_valid(p, required, sizeof(*required));
    if (rc) return rc;
    if ((!text && capacity) || (text && (capacity > UINTPTR_MAX - (uintptr_t)text ||
        explanation_overlap(text, capacity, p, p->storage_bytes) ||
        explanation_overlap(text, capacity, required, sizeof(*required)))))
        return MAELYS_DATALOG_STATUS_INVALID_ARGUMENT;
    const maelys_datalog_context_t *modules = p->owner->owner->program.ruleset->modules;
    proof_writer measure = {NULL, 0, SIZE_MAX, MAELYS_DATALOG_STATUS_OK, modules};
    rc = proof_document(&measure, p);
    if (rc) return rc;
    *required = measure.length;
    if (!text) return MAELYS_DATALOG_STATUS_OK;
    if (capacity <= measure.length) {
        if (capacity) text[0] = '\0';
        return MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE;
    }
    proof_writer write = {text, 0, capacity, MAELYS_DATALOG_STATUS_OK, modules};
    rc = proof_document(&write, p);
    text[rc ? 0 : write.length] = '\0';
    return rc;
}
