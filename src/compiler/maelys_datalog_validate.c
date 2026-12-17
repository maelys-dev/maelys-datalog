/* SPDX-License-Identifier: MPL-2.0 */
#include "src/compiler/maelys_datalog_program_internal.h"
#include "src/core/maelys_datalog_filter.h"
#include "src/core/maelys_datalog_pipeline_testing.h"
#include <string.h>
#include <stdio.h>
_Static_assert(MAELYS_DATALOG_MAX_RULES <= UINT8_MAX + 1u,
               "unsafe alternative index must fit in the diagnostic");

typedef struct {
    maelys_datalog_internal_ruleset_t *ruleset;
    const char *file_path;
    size_t line, column;
    maelys_datalog_internal_diagnostic_t *diag;
} validation_context_t;
static void validation_diag(validation_context_t *p, maelys_datalog_diag_code_t code,
                            const char *message, const char *hint) {
    maelys_datalog_internal_diagnostic_set(p->diag, code, "parser", p->file_path, p->line, p->column,
                                  message, hint);
}
static void vars_in_atom(const maelys_datalog_internal_atom_t *a, uint32_t *mask) {
    for (size_t i = 0; i < a->arity; i++) {
        if (a->terms[i].kind == MAELYS_DATALOG_TERM_VAR &&
            a->terms[i].as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES) {
            *mask |= (1u << a->terms[i].as.variable);
        }
    }
}

static void vars_in_arith_expr(const maelys_datalog_rule_t *rule, uint8_t root, uint32_t *mask) {
    if (!rule || !mask || root >= rule->expr_node_count ||
        root == MAELYS_DATALOG_ARITH_EXPR_NO_NODE) {
        return;
    }
    const maelys_datalog_arith_expr_node_t *node = &rule->expr_nodes[root];
    switch (node->kind) {
    case MAELYS_DATALOG_ARITH_EXPR_VAR:
        if (node->term.as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES) {
            *mask |= (1u << node->term.as.variable);
        }
        return;
    case MAELYS_DATALOG_ARITH_EXPR_ADD:
    case MAELYS_DATALOG_ARITH_EXPR_SUB:
    case MAELYS_DATALOG_ARITH_EXPR_MUL:
        vars_in_arith_expr(rule, node->left, mask);
        vars_in_arith_expr(rule, node->right, mask);
        return;
    case MAELYS_DATALOG_ARITH_EXPR_INT_LITERAL:
    default:
        return;
    }
}

/* The validated expression trees are bounded. Visit leaves in source order,
 * even when only one operand of a comparison has a simple term. */
static unsigned first_unsafe_expr_variable(const maelys_datalog_rule_t *rule,
                                           uint8_t root, uint32_t mask) {
    if (root >= rule->expr_node_count)
        return MAELYS_DATALOG_MAX_RULE_VARIABLES;
    const maelys_datalog_arith_expr_node_t *node = &rule->expr_nodes[root];
    if (node->kind == MAELYS_DATALOG_ARITH_EXPR_VAR) {
        unsigned variable = node->term.as.variable;
        if (variable < MAELYS_DATALOG_MAX_RULE_VARIABLES &&
            (mask & (UINT32_C(1) << variable)))
            return variable;
    } else if (node->kind != MAELYS_DATALOG_ARITH_EXPR_INT_LITERAL) {
        unsigned left = first_unsafe_expr_variable(rule, node->left, mask);
        if (left != MAELYS_DATALOG_MAX_RULE_VARIABLES)
            return left;
        return first_unsafe_expr_variable(rule, node->right, mask);
    }
    return MAELYS_DATALOG_MAX_RULE_VARIABLES;
}

/* Error-path only. Reuse retained spellings; the parser refines the source
 * position from its original input without retaining another names/offset table. */
static void unsafe_variable(validation_context_t *p,
                            const maelys_datalog_rule_t *rule, uint32_t mask) {
    if (!p->diag || !mask)
        return;
    unsigned variable = MAELYS_DATALOG_MAX_RULE_VARIABLES;
#define PICK(t)                                                                \
    do {                                                                       \
        const maelys_datalog_internal_term_t *term = (t);                      \
        if (variable == MAELYS_DATALOG_MAX_RULE_VARIABLES &&                   \
            term->kind == MAELYS_DATALOG_TERM_VAR &&                           \
            term->as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES &&           \
            (mask & (UINT32_C(1) << term->as.variable)))                       \
            variable = term->as.variable;                                      \
    } while (0)
    for (size_t i = 0; i < rule->head.arity; ++i)
        PICK(&rule->head.terms[i]);
    for (size_t i = 0; i < rule->body_count &&
                       variable == MAELYS_DATALOG_MAX_RULE_VARIABLES; ++i) {
        const maelys_datalog_literal_t *l = &rule->body[i];
        if (l->kind == MAELYS_DATALOG_LITERAL_COMPARISON && l->has_arith_expr) {
            variable = first_unsafe_expr_variable(rule, l->lhs_expr_root, mask);
            if (variable == MAELYS_DATALOG_MAX_RULE_VARIABLES)
                variable = first_unsafe_expr_variable(rule, l->rhs_expr_root, mask);
            continue;
        }
        if (maelys_datalog_literal_is_aggregate(l->kind))
            PICK(&l->lhs);
        if (l->kind == MAELYS_DATALOG_LITERAL_ATOM ||
            l->kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM ||
            maelys_datalog_literal_is_aggregate(l->kind))
            for (size_t j = 0; j < l->atom.arity; ++j)
                PICK(&l->atom.terms[j]);
        if (l->kind == MAELYS_DATALOG_LITERAL_COMPARISON ||
            maelys_datalog_literal_is_aggregate(l->kind)) {
            PICK(&l->lhs);
            PICK(&l->rhs);
        }
        if (l->kind == MAELYS_DATALOG_LITERAL_FILTER)
            PICK(&l->filter_value);
    }
#undef PICK
    if (variable == MAELYS_DATALOG_MAX_RULE_VARIABLES)
        return;
    const maelys_datalog_program_t program = {.ruleset = p->ruleset};
    const char *name = NULL;
    if (maelys_datalog_program_rule_variable_name(&program, rule->rule_id - 1u,
                                                  variable, &name)) {
        snprintf(p->diag->token, sizeof(p->diag->token), "?%u", variable);
    } else
        snprintf(p->diag->token, sizeof(p->diag->token), "%s", name);
    /* This private field is not exported as a term section for safety errors.
     */
    p->diag->term_index = (uint8_t)variable;
}
static maelys_result_t validate_rule_impl(validation_context_t *p,
                                          const maelys_datalog_rule_t *rule) {
    maelys_datalog_internal_ruleset_t *r = p->ruleset;
    const maelys_datalog_predicate_entry_t *head_def =
        maelys_datalog_predicate_registry_get(&r->registry, rule->head.predicate_id);
    uint32_t head_vars = 0;
    uint32_t body_vars = 0;
    vars_in_atom(&rule->head, &head_vars);
    for (size_t i = 0; i < rule->body_count; i++) {
        if (rule->body[i].kind == MAELYS_DATALOG_LITERAL_ATOM) {
            vars_in_atom(&rule->body[i].atom, &body_vars);
            if (rule->body[i].atom.predicate_id == rule->head.predicate_id)
                r->has_positive_recursion = 1;
        }
    }
    /* Aggregate inputs are scoped; outputs are generated bindings. Group keys
     * must have an ordinary positive source, independently of join order. */
    uint32_t positive_vars = body_vars, outside = head_vars | body_vars;
    for (size_t i = 0; i < rule->body_count; ++i) {
        const maelys_datalog_literal_t *l = &rule->body[i];
        if (maelys_datalog_literal_is_aggregate(l->kind)) {
            uint32_t source_vars = 0;
            vars_in_atom(&l->atom, &source_vars);
            if (l->lhs.as.variable == l->rhs.as.variable ||
                !(source_vars & (UINT32_C(1) << l->lhs.as.variable)) ||
                (source_vars & (UINT32_C(1) << l->rhs.as.variable))) {
                validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                    "aggregate result variable must differ from the projected variable and must not occur in the source atom",
                    "use count(U, member(G,U), N): project a source variable U and use a distinct result N outside the source atom");
                unsafe_variable(p, rule, UINT32_C(1) <<
                    (!(source_vars & (UINT32_C(1) << l->lhs.as.variable))
                        ? l->lhs.as.variable : l->rhs.as.variable));
                return MAELYS_ERR_INVALID_FIELD;
            }
            body_vars |= UINT32_C(1) << l->rhs.as.variable;
            outside |= UINT32_C(1) << l->rhs.as.variable;
            uint32_t keys = 0;
            vars_in_atom(&l->atom, &keys);
            keys &= (UINT32_C(1) << MAELYS_DATALOG_NAMED_VARIABLE_COUNT) - 1u;
            keys &= ~(UINT32_C(1) << l->lhs.as.variable);
            outside |= keys;
            if (keys & ~positive_vars) {
                validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                                "aggregate group variable is not positively bound",
                                "bind group keys in ordinary positive body atoms");
                unsafe_variable(p, rule, keys & ~positive_vars);
                return MAELYS_ERR_INVALID_FIELD;
            }
        } else if (l->kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM) {
            vars_in_atom(&l->atom, &outside);
        } else if (l->kind == MAELYS_DATALOG_LITERAL_FILTER) {
            if (l->filter_value.kind == MAELYS_DATALOG_TERM_VAR)
                outside |= UINT32_C(1) << l->filter_value.as.variable;
        } else if (l->kind == MAELYS_DATALOG_LITERAL_COMPARISON) {
            if (l->has_arith_expr) {
                vars_in_arith_expr(rule, l->lhs_expr_root, &outside);
                vars_in_arith_expr(rule, l->rhs_expr_root, &outside);
            } else {
                if (l->lhs.kind == MAELYS_DATALOG_TERM_VAR)
                    outside |= UINT32_C(1) << l->lhs.as.variable;
                if (l->rhs.kind == MAELYS_DATALOG_TERM_VAR)
                    outside |= UINT32_C(1) << l->rhs.as.variable;
            }
        }
    }
    for (size_t i = 0; i < rule->body_count; ++i) {
        const maelys_datalog_literal_t *l = &rule->body[i];
        if (!maelys_datalog_literal_is_aggregate(l->kind)) continue;
        uint32_t locals = 0;
        vars_in_atom(&l->atom, &locals);
        locals &= ~((UINT32_C(1) << MAELYS_DATALOG_NAMED_VARIABLE_COUNT) - 1u);
        locals |= UINT32_C(1) << l->lhs.as.variable;
        if (outside & locals) {
            validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                            "aggregate local variable escapes its scope",
                            "use distinct variables for local projection and existential terms");
            unsafe_variable(p, rule, outside & locals);
            return MAELYS_ERR_INVALID_FIELD;
        }
    }
    for (size_t i = 0; i < rule->body_count; i++) {
        if (rule->body[i].kind == MAELYS_DATALOG_LITERAL_FILTER) {
            const maelys_datalog_internal_term_t *value = &rule->body[i].filter_value;
            if (value->kind == MAELYS_DATALOG_TERM_VAR &&
                value->as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES &&
                ((1u << value->as.variable) & ~body_vars)) {
                validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                                "filter variable not bound by positive body atom",
                                "bind the filter value in a positive body atom first");
                unsafe_variable(p, rule, UINT32_C(1) << value->as.variable);
                maelys_datalog_internal_diagnostic_set_predicate(p->diag, head_def->name, head_def->arity);
                return MAELYS_ERR_INVALID_FIELD;
            }
        }
    }
    for (size_t i = 0; i < rule->body_count; i++) {
        if (rule->body[i].kind == MAELYS_DATALOG_LITERAL_COMPARISON) {
            uint32_t cmp_vars = 0;
            if (rule->body[i].has_arith_expr) {
                vars_in_arith_expr(rule, rule->body[i].lhs_expr_root, &cmp_vars);
                vars_in_arith_expr(rule, rule->body[i].rhs_expr_root, &cmp_vars);
            } else {
                if (rule->body[i].lhs.kind == MAELYS_DATALOG_TERM_VAR &&
                    rule->body[i].lhs.as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES) {
                    cmp_vars |= (1u << rule->body[i].lhs.as.variable);
                }
                if (rule->body[i].rhs.kind == MAELYS_DATALOG_TERM_VAR &&
                    rule->body[i].rhs.as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES) {
                    cmp_vars |= (1u << rule->body[i].rhs.as.variable);
                }
            }
            if (cmp_vars & ~body_vars) {
                validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                                "comparison variable not bound by positive body atom",
                                "bind all comparison variables in positive body atoms first; arithmetic comparisons never bind variables");
                unsafe_variable(p, rule, cmp_vars & ~body_vars);
                maelys_datalog_internal_diagnostic_set_predicate(p->diag, head_def->name, head_def->arity);
                return MAELYS_ERR_INVALID_FIELD;
            }
        }
    }
    for (size_t i = 0; i < rule->body_count; i++) {
        if (rule->body[i].kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM) {
            uint32_t neg_vars = 0;
            vars_in_atom(&rule->body[i].atom, &neg_vars);
            if (neg_vars & ~body_vars) {
                validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                                "negated atom variable not bound by positive body atom",
                                "bind all not() variables in positive body atoms first");
                unsafe_variable(p, rule, neg_vars & ~body_vars);
                maelys_datalog_internal_diagnostic_set_predicate(p->diag, head_def->name, head_def->arity);
                return MAELYS_ERR_INVALID_FIELD;
            }
        }
    }
    if (head_vars & ~body_vars) {
        validation_diag(p, MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE,
                        "head variable not bound by positive body atom",
                        "bind every head variable in a positive body atom");
        unsafe_variable(p, rule, head_vars & ~body_vars);
        maelys_datalog_internal_diagnostic_set_predicate(p->diag, head_def->name, head_def->arity);
        return MAELYS_ERR_INVALID_FIELD;
    }
    return MAELYS_OK;
}

static maelys_result_t assign_strata_impl(validation_context_t *p) {
    if (!p || !p->ruleset)
        return MAELYS_ERR_INVALID_ARGUMENT;
    maelys_datalog_internal_ruleset_t *ruleset = p->ruleset;
    if (!ruleset->negation_supported && !ruleset->aggregates_supported)
        return MAELYS_OK;

    memset(ruleset->strata, 0, sizeof(ruleset->strata));
    ruleset->max_stratum = 0;
    ruleset->strata_assigned = 0;

    /* Keep a maximizing dependency for each update. After more than N passes,
     * following N predecessors reaches a cycle, rather than a downstream head.
     * Do not apply the stratum ceiling until convergence: a cycle is not a
     * finite policy whose required number of strata exceeds the build bound. */
    maelys_datalog_predicate_id_t predecessor[MAELYS_DATALOG_MAX_PREDICATES] = {0};
    maelys_datalog_predicate_id_t updated = 0;
    int changed = 1;
    size_t iters = 0;
    while (changed && iters <= MAELYS_DATALOG_MAX_PREDICATES) {
        changed = 0;
        for (size_t r = 0; r < ruleset->rule_count; r++) {
            const maelys_datalog_rule_t *rule = &ruleset->rules[r];
            maelys_datalog_predicate_id_t hpid = rule->head.predicate_id;
            if (hpid >= MAELYS_DATALOG_MAX_PREDICATES)
                return MAELYS_ERR_INVALID_FIELD;
            uint32_t s = ruleset->strata[hpid];
            for (size_t i = 0; i < rule->body_count; i++) {
                const maelys_datalog_literal_t *literal = &rule->body[i];
                if (literal->kind != MAELYS_DATALOG_LITERAL_ATOM &&
                    literal->kind != MAELYS_DATALOG_LITERAL_NEGATED_ATOM &&
                    !maelys_datalog_literal_is_aggregate(literal->kind)) {
                    continue;
                }
                maelys_datalog_predicate_id_t bpid = literal->atom.predicate_id;
                if (bpid >= MAELYS_DATALOG_MAX_PREDICATES)
                    return MAELYS_ERR_INVALID_FIELD;
                uint32_t ns = ruleset->strata[bpid];
                if (literal->kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM ||
                    maelys_datalog_literal_is_aggregate(literal->kind)) {
                    ns += 1u;
                }
                if (ns > s) {
                    s = ns;
                    predecessor[hpid] = bpid;
                }
            }
            if (s > ruleset->strata[hpid]) {
                ruleset->strata[hpid] = s;
                updated = hpid;
                changed = 1;
            }
        }
        iters++;
    }

    if (changed) {
        validation_diag(p, MAELYS_DATALOG_DIAG_POLICY_NOT_STRATIFIABLE,
                        "stratification cycle", ruleset->aggregates_supported
                            ? "remove recursion through count or negation"
                            : "remove recursion through negation");
        for (size_t i = 0; i < MAELYS_DATALOG_MAX_PREDICATES; ++i)
            updated = predecessor[updated];
        for (size_t r=0;r<ruleset->rule_count;++r) {
            const maelys_datalog_rule_t *rule=&ruleset->rules[r];
            int head_in=0; size_t node=updated;
            for(size_t k=0;k<MAELYS_DATALOG_MAX_PREDICATES;++k){if(node==rule->head.predicate_id)head_in=1;node=predecessor[node];}
            if(!head_in)continue;
            for(size_t j=0;j<rule->body_count;++j){
                const maelys_datalog_literal_t *l=&rule->body[j];
                if(l->kind!=MAELYS_DATALOG_LITERAL_NEGATED_ATOM && !maelys_datalog_literal_is_aggregate(l->kind))continue;
                int body_in=0;node=updated;
                for(size_t k=0;k<MAELYS_DATALOG_MAX_PREDICATES;++k){if(node==l->atom.predicate_id)body_in=1;node=predecessor[node];}
                if(body_in){if(p->diag){p->diag->line=ruleset->rule_sources[r].line;p->diag->column=ruleset->rule_sources[r].column;}goto cycle_location_found;}
            }
        }
cycle_location_found:;
        const maelys_datalog_predicate_entry_t *pred =
            maelys_datalog_predicate_registry_get(&ruleset->registry, updated);
        if (pred) maelys_datalog_internal_diagnostic_set_predicate(p->diag, pred->name, pred->arity);
        return MAELYS_ERR_INVALID_FIELD;
    }

    uint32_t max = 0;
    for (size_t i = 0; i < MAELYS_DATALOG_MAX_PREDICATES; i++) {
        if (ruleset->strata[i] > max)
            max = ruleset->strata[i];
    }
    if (max >= MAELYS_DATALOG_MAX_STRATA) {
        validation_diag(p, MAELYS_DATALOG_DIAG_POLICY_NOT_STRATIFIABLE,
                        "negation depth exceeds stratum limit",
                        "reduce the required number of strata");
        maelys_datalog_internal_diagnostic_set_limit(p->diag,
            MAELYS_DATALOG_LIMIT_MAX_STRATA, (size_t)max + 1u, MAELYS_DATALOG_MAX_STRATA);
        /* Positive edges can inherit the maximum, including via a self-loop.
         * Report the first strict dependency that actually requires it. */
        for (size_t r = 0; r < ruleset->rule_count; ++r) {
            const maelys_datalog_rule_t *rule = &ruleset->rules[r];
            maelys_datalog_predicate_id_t pid = rule->head.predicate_id;
            if (ruleset->strata[pid] != max)
                continue;
            for (size_t j = 0; j < rule->body_count; ++j) {
                const maelys_datalog_literal_t *literal = &rule->body[j];
                if (literal->kind != MAELYS_DATALOG_LITERAL_NEGATED_ATOM &&
                    !maelys_datalog_literal_is_aggregate(literal->kind))
                    continue;
                if (ruleset->strata[literal->atom.predicate_id] + 1u != max)
                    continue;
                if (p->diag) {
                    p->diag->line = ruleset->rule_sources[r].line;
                    p->diag->column = ruleset->rule_sources[r].column;
                }
                const maelys_datalog_predicate_entry_t *pred =
                    maelys_datalog_predicate_registry_get(&ruleset->registry, pid);
                if (pred)
                    maelys_datalog_internal_diagnostic_set_predicate(p->diag, pred->name, pred->arity);
                return MAELYS_ERR_INVALID_FIELD;
            }
        }
        return MAELYS_ERR_INVALID_FIELD;
    }
    ruleset->max_stratum = max;
    ruleset->strata_assigned = 1;
    return MAELYS_OK;
}

static int valid_term(const maelys_datalog_internal_ruleset_t *r, const maelys_datalog_internal_term_t *t,
                      int variables) {
    switch (t->kind) {
    case MAELYS_DATALOG_TERM_SYMBOL:
        return maelys_datalog_symbol_id_is_valid(&r->symbols, t->as.symbol);
    case MAELYS_DATALOG_TERM_INT:
        return t->as.integer >= 0 && t->as.integer <= MAELYS_DATALOG_MAX_INT;
    case MAELYS_DATALOG_TERM_BOOL:
        return t->as.boolean == 0 || t->as.boolean == 1;
    case MAELYS_DATALOG_TERM_VAR:
        return variables && t->as.variable < MAELYS_DATALOG_MAX_RULE_VARIABLES;
    default:
        return 0;
    }
}
static int valid_atom(const maelys_datalog_internal_ruleset_t *r, const maelys_datalog_internal_atom_t *a,
                      int variables) {
    const maelys_datalog_predicate_entry_t *d =
        maelys_datalog_predicate_registry_get(&r->registry, a->predicate_id);
    if (!d || a->arity > MAELYS_DATALOG_MAX_TERMS || a->arity != d->arity)
        return 0;
    for (size_t i = 0; i < a->arity; ++i)
        if (!valid_term(r, &a->terms[i], variables))
            return 0;
    return 1;
}
static int valid_expressions(const maelys_datalog_internal_ruleset_t *r, const maelys_datalog_rule_t *rule) {
    if (rule->expr_node_count > MAELYS_DATALOG_MAX_ARITH_EXPR_NODES)
        return 0;
    size_t expanded[MAELYS_DATALOG_MAX_ARITH_EXPR_NODES] = {0};
    for (size_t i = 0; i < rule->expr_node_count; ++i) {
        const maelys_datalog_arith_expr_node_t *n = &rule->expr_nodes[i];
        if (n->kind == MAELYS_DATALOG_ARITH_EXPR_INT_LITERAL ||
            n->kind == MAELYS_DATALOG_ARITH_EXPR_VAR) {
            if (n->term.kind != (n->kind == MAELYS_DATALOG_ARITH_EXPR_INT_LITERAL
                                     ? MAELYS_DATALOG_TERM_INT
                                     : MAELYS_DATALOG_TERM_VAR) ||
                !valid_term(r, &n->term, 1))
                return 0;
        } else if (n->kind >= MAELYS_DATALOG_ARITH_EXPR_ADD &&
                   n->kind <= MAELYS_DATALOG_ARITH_EXPR_MUL) {
            if (n->left >= i || n->right >= i)
                return 0; /* no cycles/forward edges */
            expanded[i] = expanded[n->left] + expanded[n->right];
        } else
            return 0;
        /* The reference evaluates recursively. Shared DAG edges must not turn
         * a bounded node array into exponentially many visits. Standard parser
         * trees already satisfy this expanded-tree bound. */
        if (++expanded[i] > MAELYS_DATALOG_MAX_ARITH_EXPR_NODES)
            return 0;
    }
    return 1;
}
static int valid_literal_impl(const maelys_datalog_internal_ruleset_t *r, const maelys_datalog_rule_t *rule,
                              const maelys_datalog_literal_t *l, int check_aggregate_variables) {
    if (l->kind == MAELYS_DATALOG_LITERAL_ATOM || l->kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM)
        return valid_atom(r, &l->atom, 1);
    if (l->kind == MAELYS_DATALOG_LITERAL_COMPARISON) {
        if (l->op < MAELYS_DATALOG_CMP_EQ || l->op > MAELYS_DATALOG_CMP_GTE)
            return 0;
        if (l->has_arith_expr == 1)
            return l->lhs_expr_root < rule->expr_node_count &&
                   l->rhs_expr_root < rule->expr_node_count;
        if (l->has_arith_expr || !valid_term(r, &l->lhs, 1) || !valid_term(r, &l->rhs, 1))
            return 0;
        if (l->lhs.kind != MAELYS_DATALOG_TERM_VAR && l->rhs.kind != MAELYS_DATALOG_TERM_VAR) {
            if (l->lhs.kind != l->rhs.kind)
                return 0;
            if (l->lhs.kind != MAELYS_DATALOG_TERM_INT && l->op > MAELYS_DATALOG_CMP_NEQ)
                return 0;
        }
        return 1;
    }
    if (maelys_datalog_literal_is_aggregate(l->kind)) {
        if (!valid_atom(r, &l->atom, 1) ||
            l->lhs.kind != MAELYS_DATALOG_TERM_VAR ||
            l->rhs.kind != MAELYS_DATALOG_TERM_VAR ||
            !valid_term(r, &l->lhs, 1) || !valid_term(r, &l->rhs, 1) ||
            l->lhs.as.variable >= MAELYS_DATALOG_NAMED_VARIABLE_COUNT ||
            l->rhs.as.variable >= MAELYS_DATALOG_NAMED_VARIABLE_COUNT) return 0;
        if (!check_aggregate_variables) return 1;
        if (l->lhs.as.variable == l->rhs.as.variable) return 0;
        uint32_t variables = 0;
        vars_in_atom(&l->atom, &variables);
        return (variables & (UINT32_C(1) << l->lhs.as.variable)) &&
               !(variables & (UINT32_C(1) << l->rhs.as.variable));
    }
    if (l->kind == MAELYS_DATALOG_LITERAL_FILTER) {
        if (l->filter_program_index >= r->filter_program_count ||
            (l->filter_value.kind != MAELYS_DATALOG_TERM_SYMBOL &&
             l->filter_value.kind != MAELYS_DATALOG_TERM_VAR) ||
            !valid_term(r, &l->filter_value, 1))
            return 0;
        return r->filter_programs[l->filter_program_index].kind == l->filter_kind;
    }
    return 0;
}

static int valid_literal(const maelys_datalog_internal_ruleset_t *r,
                         const maelys_datalog_rule_t *rule, const maelys_datalog_literal_t *l) {
    return valid_literal_impl(r, rule, l, 1);
}

/* Preserve the low-level parser's clause atomicity even though validation is
 * now a single pass after lowering. Third-party IR has no parser checkpoint. */
static void reject_parsed_clause(maelys_datalog_internal_ruleset_t *r,
                                 const maelys_datalog_parse_origin_t *origin, size_t index,
                                 maelys_datalog_internal_diagnostic_t *diag) {
    if (!origin || !origin->rules[index].end.line) return;
    const maelys_datalog_clause_origin_t *c = &origin->rules[index];
    if (diag) {
        if (diag->code == MAELYS_DATALOG_DIAG_PARSER_UNSAFE_VARIABLE && diag->token[0]) {
            diag->unsafe_alternative = (uint8_t)(index - c->first_rule);
        } else {
            diag->line = c->end.line;
            diag->column = c->end.column;
            memcpy(diag->token, ".", 2);
        }
    }
    memset(r->rules + c->first_rule, 0,
           (r->rule_count - c->first_rule) * sizeof(r->rules[0]));
    memset(r->rule_sources + c->first_rule, 0,
           (r->rule_count - c->first_rule) * sizeof(r->rule_sources[0]));
    memset(r->facts + c->first_fact, 0,
           (r->fact_count - c->first_fact) * sizeof(r->facts[0]));
    memset(r->filter_programs + c->first_filter, 0,
           (r->filter_program_count - c->first_filter) * sizeof(r->filter_programs[0]));
    memset(r->filter_pattern_pool + c->first_pattern_byte, 0,
           r->filter_pattern_pool_used - c->first_pattern_byte);
    r->rule_count = c->first_rule;
    r->fact_count = c->first_fact;
    r->filter_program_count = c->first_filter;
    r->filter_pattern_pool_used = c->first_pattern_byte;
    r->has_positive_recursion = 0;
    for (size_t i = 0; i < r->rule_count; ++i)
        for (size_t j = 0; j < r->rules[i].body_count; ++j)
            if (r->rules[i].body[j].kind == MAELYS_DATALOG_LITERAL_ATOM &&
                r->rules[i].body[j].atom.predicate_id == r->rules[i].head.predicate_id)
                r->has_positive_recursion = 1;
}

static maelys_result_t validate_program_impl(maelys_datalog_internal_ruleset_t *r, const char *file,
                                             const maelys_datalog_parse_origin_t *origin,
                                             maelys_datalog_internal_diagnostic_t *diag, int strata) {
    if (!r || !r->loaded || !r->registry.frozen)
        return MAELYS_ERR_INVALID_STATE;
    size_t line = 0, column = 0;
    r->program_validated = 0;
    r->aggregates_supported = 0;
    r->compiled_fingerprint[0] = 0;
    if (r->registry.count > MAELYS_DATALOG_MAX_PREDICATES ||
        r->rule_count > MAELYS_DATALOG_MAX_RULES || r->fact_count > MAELYS_DATALOG_MAX_RULE_FACTS ||
        r->filter_program_count > MAELYS_DATALOG_MAX_FILTER_PROGRAMS ||
        r->filter_pattern_pool_used > MAELYS_DATALOG_FILTER_PATTERN_POOL_BYTES)
        goto malformed;
    for (size_t i = 0; i < r->filter_program_count; ++i) {
        const maelys_datalog_filter_program_t *f = &r->filter_programs[i];
        if (f->pattern_length > MAELYS_DATALOG_MAX_FILTER_PATTERN_BYTES ||
            f->pattern_offset > r->filter_pattern_pool_used ||
            f->pattern_length > r->filter_pattern_pool_used - f->pattern_offset)
            goto malformed;
        maelys_result_t rc = maelys_datalog_filter_validate_in(r->modules,
            (maelys_datalog_filter_kind_t)f->kind, r->filter_pattern_pool + f->pattern_offset,
            f->pattern_length);
        if (rc != MAELYS_OK) {
            maelys_datalog_internal_diagnostic_set(diag, MAELYS_DATALOG_DIAG_PARSER_INVALID_FILTER,
                                          "validate", file, 0, 0, "invalid filter program",
                                          "check the provider and pattern");
            for (size_t k = 0; origin && k < r->rule_count; ++k) {
                for (size_t j = 0; j < r->rules[k].body_count &&
                                   j < MAELYS_DATALOG_MAX_BODY_LITERALS; ++j) {
                    const maelys_datalog_literal_t *l = &r->rules[k].body[j];
                    if (l->kind == MAELYS_DATALOG_LITERAL_FILTER && l->filter_program_index == i) {
                        if (origin->rules[k].end.line)
                            maelys_datalog_internal_diagnostic_set(diag, MAELYS_DATALOG_DIAG_PARSER_INVALID_FILTER,
                                "parser", file, 0, 0, "filter module rejected the pattern",
                                "use a pattern supported by the registered filter module");
                        reject_parsed_clause(r, origin, k, diag);
                        return rc;
                    }
                }
            }
            return rc;
        }
    }
    for (size_t i = 0; i < r->fact_count; ++i) {
        if (!valid_atom(r, MAELYS_DATALOG_FACT_ATOM_REF(&r->facts[i]), 0))
            goto malformed;
        const maelys_datalog_predicate_entry_t *d =
            maelys_datalog_predicate_registry_get(&r->registry, r->facts[i].predicate_id);
        if (!(d->kind_flags & MAELYS_DATALOG_PRED_KIND_POLICY_FACT))
            goto malformed;
    }
    for (size_t i = 0; i < r->rule_count; ++i) {
        const maelys_datalog_rule_t *rule = &r->rules[i];
        line = r->rule_sources[i].line;
        column = r->rule_sources[i].column;
        if (rule->rule_id != i + 1u || rule->body_count == 0 ||
            rule->body_count > MAELYS_DATALOG_MAX_BODY_LITERALS || !valid_atom(r, &rule->head, 1) ||
            !valid_expressions(r, rule))
            goto malformed;
        const maelys_datalog_predicate_entry_t *head =
            maelys_datalog_predicate_registry_get(&r->registry, rule->head.predicate_id);
        if (!(head->kind_flags & MAELYS_DATALOG_PRED_KIND_IDB) ||
            (head->kind_flags & (MAELYS_DATALOG_PRED_KIND_EDB | MAELYS_DATALOG_PRED_KIND_POLICY_FACT))) {
            if (origin && origin->rules[i].end.line) {
                validation_context_t p = {r, file, line, column, diag};
                validation_diag(&p, MAELYS_DATALOG_DIAG_PARSER_RULE_HEAD_EDB_FORBIDDEN,
                    "base predicate used in rule head",
                    "EDB/runtime and policy fact predicates cannot appear in rule heads");
                maelys_datalog_internal_diagnostic_set_predicate(diag, head->name, head->arity);
                reject_parsed_clause(r, origin, i, diag);
                return MAELYS_ERR_INVALID_FIELD;
            }
            goto malformed;
        }
        for (size_t j = 0; j < rule->body_count; ++j) {
            if (!valid_literal(r, rule, &rule->body[j])) {
                /* Parsed author input gets a safety diagnostic before the
                 * defensive IR guard. Malformed third-party IR keeps its guard. */
                if (origin && origin->rules[i].end.line &&
                    valid_literal_impl(r, rule, &rule->body[j], 0)) {
                    validation_context_t p = {r, file, line, column, diag};
                    maelys_result_t rc = validate_rule_impl(&p, rule);
                    if (rc != MAELYS_OK) {
                        reject_parsed_clause(r, origin, i, diag);
                        return rc;
                    }
                }
                goto malformed;
            }
            if (rule->body[j].kind == MAELYS_DATALOG_LITERAL_NEGATED_ATOM)
                r->negation_supported = 1;
            if (maelys_datalog_literal_is_aggregate(rule->body[j].kind))
                r->aggregates_supported = 1;
        }
        validation_context_t p = {r, file, line, column, diag};
        maelys_result_t rc = validate_rule_impl(&p, rule);
        if (rc != MAELYS_OK) {
            reject_parsed_clause(r, origin, i, diag);
            return rc;
        }
    }
    if (!strata)
        return MAELYS_OK;
    validation_context_t p = {r, file, origin && origin->eof.line ? origin->eof.line : line,
                             origin && origin->eof.line ? origin->eof.column : column, diag};
    maelys_result_t rc = assign_strata_impl(&p);
    if (rc == MAELYS_OK) r->program_validated = 1;
    return rc;
malformed:
    maelys_datalog_internal_diagnostic_set(
        diag, MAELYS_DATALOG_DIAG_MALFORMED_PROGRAM, "validate", file, line, column,
        "malformed intermediate program",
        "check term kinds, predicate roles, expression indices and program bounds");
    return MAELYS_ERR_INVALID_FIELD;
}

maelys_result_t maelys_datalog_validate_program(maelys_datalog_internal_ruleset_t *r, const char *file,
                                                const maelys_datalog_parse_origin_t *origin,
                                                maelys_datalog_internal_diagnostic_t *diag) {
    MAELYS_DATALOG_COUNT_PIPELINE(validations);
    return validate_program_impl(r, file, origin, diag, 1);
}

/* After a parse failure, the clauses parsed so far still receive the same
 * clause-local checks the former per-clause parser applied before reaching the
 * failing clause, so the earliest error in source order is the one reported.
 * Stratification is a whole-program property and always ran after the last
 * clause; it is not part of this pass. */
maelys_result_t maelys_datalog_validate_parsed_prefix(maelys_datalog_internal_ruleset_t *r,
                                                      const char *file,
                                                      const maelys_datalog_parse_origin_t *origin,
                                                      maelys_datalog_internal_diagnostic_t *diag) {
    return validate_program_impl(r, file, origin, diag, 0);
}
