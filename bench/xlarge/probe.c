/* SPDX-License-Identifier: MPL-2.0 */
/* Standalone installed-SDK consumer. The independent checker is study.py. */
#include <maelys/datalog.h>
#include <maelys/datalog_builders.h>
#include <maelys/datalog_program.h>
#include <maelys/datalog_resources.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x)                                                                                             \
    do {                                                                                                     \
        if (!(x)) {                                                                                          \
            fprintf(stderr, "line %d failed %s\n", __LINE__, #x);                                            \
            exit(1);                                                                                         \
        }                                                                                                    \
    } while (0)
#define OK(x) CHECK((x) == MAELYS_DATALOG_STATUS_OK)
#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))

#ifdef MEASURE_ALLOCATIONS
void allocation_start(void);
void allocation_end(const char *, int);
#else
#define allocation_start() ((void)0)
#define allocation_end(stage, forbid) ((void)0)
#endif

static const char *const rules[] = {
    "hierarchy(G,U,D) :- role(G,U,R1), role(G,D,R2), role_rank(R1,N1), role_rank(R2,N2), N1 > N2. "
    "outranks(G,U,D) :- request(G,U,D), hierarchy(G,U,D).",
    "outranks(G,U,D) :- request(G,U,D), role(G,U,R1), role(G,D,R2), role_rank(R1,N1), role_rank(R2,N2), N1 > "
    "N2.",
    "src_role(G,U,D,R) :- request(G,U,D), role(G,U,R). "
    "dst_role(G,U,D,S) :- request(G,U,D), role(G,D,S). "
    "src_rank(G,U,D,H) :- src_role(G,U,D,R), role_rank(R,H). "
    "dst_rank(G,U,D,L) :- dst_role(G,U,D,S), role_rank(S,L). "
    "outranks(G,U,D) :- src_rank(G,U,D,H), dst_rank(G,U,D,L), H > L."};

typedef maelys_datalog_session_resource_request_t request_t;
typedef maelys_datalog_fact_t fact_t;
typedef struct {
    fact_t *facts;
    char (*names)[33];
    size_t count, n;
    int width;
    const char *variant;
} batch_t;

static size_t limit(maelys_datalog_limit_t kind) {
    size_t n;
    OK(maelys_datalog_limit_get(kind, &n));
    return n;
}

static fact_t fact(const char *name, int a, int b, int c) {
    fact_t f = {.predicate = name, .arity = c < 0 ? 2 : 3};
    int values[] = {a, b, c};
    for (size_t j = 0; j < f.arity; j++) {
        f.terms[j].kind = MAELYS_DATALOG_VALUE_INTEGER;
        f.terms[j].as.integer = values[j];
    }
    return f;
}

static maelys_datalog_value_t member(const batch_t *b, size_t i) {
    if (b->width)
        return (maelys_datalog_value_t){.kind = MAELYS_DATALOG_VALUE_SYMBOL, .as.symbol = b->names[i]};
    return (maelys_datalog_value_t){.kind = MAELYS_DATALOG_VALUE_INTEGER, .as.integer = (int64_t)i};
}

static batch_t generate(size_t n, int width, const char *variant) {
    batch_t b = {.n = n, .width = width, .variant = variant};
    b.facts = calloc(n + 4, sizeof(*b.facts));
    b.names = calloc(n, sizeof(*b.names));
    CHECK(b.facts && b.names);
    for (size_t i = 0; i < n; i++) {
        if (width)
            CHECK(snprintf(b.names[i], sizeof(*b.names), "%0*zu", width, i) == width);
        if (i == n - 1 && !strcmp(variant, "absent"))
            continue;
        int group = i == n - 1 && !strcmp(variant, "separate") ? 2 : 1;
        int high = i < n / 2 && (i || strcmp(variant, "demote"));
        fact_t role = fact("role", group, 0, high ? 2 : 1);
        role.terms[1] = member(&b, i);
        b.facts[b.count++] = role;
    }
    if (!strcmp(variant, "duplicate") || !strcmp(variant, "multi")) {
        fact_t extra = b.facts[0];
        if (!strcmp(variant, "multi"))
            extra.terms[2].as.integer = 1;
        b.facts[b.count++] = extra;
    }
    b.facts[b.count++] = fact("role_rank", 2, !strcmp(variant, "equal") ? 10 : 20, -1);
    b.facts[b.count++] = fact("role_rank", 1, 10, -1);
    int swap = !strcmp(variant, "swap");
    fact_t req = fact("request", 1, 0, 0);
    req.terms[1] = member(&b, swap ? n - 1 : 0);
    req.terms[2] = member(&b, swap ? 0 : n - 1);
    b.facts[b.count++] = req;
    if (!strcmp(variant, "reverse")) {
        for (size_t i = 0; i < b.count / 2; i++) {
            fact_t tmp = b.facts[i];
            b.facts[i] = b.facts[b.count - 1 - i];
            b.facts[b.count - 1 - i] = tmp;
        }
    }
    return b;
}
static void release_batch(batch_t b) {
    free(b.facts);
    free(b.names);
}

static void check_tuple(const maelys_datalog_result_t *result, maelys_datalog_fact_view_t row,
                        const batch_t *b) {
    CHECK(row.arity == 3 && row.terms[0].kind == MAELYS_DATALOG_VALUE_INTEGER &&
          row.terms[0].as.integer == 1);
    for (size_t i = 1; i <= 2; i++) {
        maelys_datalog_term_view_t term = row.terms[i];
        size_t id = i == 1 ? 0 : b->n - 1;
        if (b->width) {
            const char *text;
            size_t length;
            CHECK(term.kind == MAELYS_DATALOG_VALUE_SYMBOL);
            OK(maelys_datalog_result_symbol_text(result, term.as.symbol_id, &text, &length));
            CHECK(length == (size_t)b->width && !memcmp(text, b->names[id], length));
        } else {
            CHECK(term.kind == MAELYS_DATALOG_VALUE_INTEGER && term.as.integer == (int64_t)id);
        }
    }
}

/* Keep failure and zero-answer success distinct. Release before retrying. */
static int observe(maelys_datalog_session_t *s, char form, const batch_t *b,
                   maelys_datalog_input_edb_t *edb) {
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    maelys_datalog_result_t *r = NULL;
    size_t used = 0, capacity = 0, count = 0;
    const char *path = edb ? "buffer" : "direct";
    maelys_datalog_status_t rc;
    if (edb) {
        rc = maelys_datalog_input_edb_add_facts(edb, b->facts, b->count, &d);
        OK(maelys_datalog_input_edb_count(edb, &count));
        OK(maelys_datalog_input_edb_text_usage(edb, &used, &capacity));
        CHECK(count == (rc ? 0 : b->count) && used <= capacity);
        if (!rc)
            rc = maelys_datalog_session_solve_edb(s, edb, &r, &d);
        else
            path = "append";
    } else
        rc = maelys_datalog_session_solve(s, b->facts, b->count, &r, &d);
    printf("case,%c,%s,%zu,%d,%s,%zu,%zu,%d,", form, b->variant, b->n, b->width, path, b->count, used, rc);
    if (rc) {
        const char *kind = maelys_datalog_limit_name(d.limit_kind);
        printf("%s,%s,%s,%zu,%zu,,\n", d.phase, maelys_datalog_diag_code_name(d.code), kind ? kind : "-",
               d.observed_count, d.limit);
        CHECK(!r && rc == MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE && d.status == rc);
        CHECK(d.present & MAELYS_DATALOG_DIAGNOSTIC_CAPACITY);
        return 0;
    }
    size_t total, rows;
    maelys_datalog_fact_view_t view[2];
    CHECK(r);
    OK(maelys_datalog_result_enumerate(r, "outranks", 3, view, LENGTH(view), &rows));
    OK(maelys_datalog_result_derived_fact_count(r, &total));
    CHECK(rows <= 1);
    if (rows)
        check_tuple(r, view[0], b);
    printf(",,,,,%zu,%zu\n", rows, total);
    OK(maelys_datalog_result_free(r));
    return 1;
}

static void retry(maelys_datalog_session_t *s, char form) {
    batch_t small = generate(4, 0, "absent");
    CHECK(observe(s, form, &small, NULL));
    release_batch(small);
}

static void matrix(maelys_datalog_session_t *s, char form, size_t e, size_t text, size_t pred) {
    size_t bytes, alignment;
    OK(maelys_datalog_input_edb_storage_requirements(e, text, &bytes, &alignment));
    void *arena = calloc(1, bytes), *copy = malloc(bytes);
    CHECK(arena && copy);
    maelys_datalog_input_edb_t *edb = NULL;
    OK(maelys_datalog_input_edb_init(arena, bytes, e, text, &edb));
    const size_t sizes[] = {16, 17, 32, 33, 63, 64, 65, 200, 255, 256, 257, 1000, 2000, 10000};
    const int widths[] = {0, 12, 32};
    for (size_t i = 0; i < LENGTH(sizes); i++) {
        for (size_t j = 0; j < LENGTH(widths); j++) {
            batch_t b = generate(sizes[i], widths[j], "base");
            if (!observe(s, form, &b, NULL))
                retry(s, form);
            OK(maelys_datalog_input_edb_clear(edb));
            memcpy(copy, arena, bytes);
            if (!observe(s, form, &b, edb)) {
                size_t count;
                OK(maelys_datalog_input_edb_count(edb, &count));
                if (!count)
                    CHECK(!memcmp(copy, arena, bytes));
                retry(s, form);
            }
            release_batch(b);
        }
    }
    /* Isolate a late text failure after a committed prefix, then append again. */
    batch_t seed = generate(8, 12, "base"), large = generate(8, 32, "base");
    OK(maelys_datalog_input_edb_free(edb));
    OK(maelys_datalog_input_edb_init(arena, bytes, e, 160, &edb));
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    OK(maelys_datalog_input_edb_add_facts(edb, seed.facts, 1, &d));
    memcpy(copy, arena, bytes);
    CHECK(maelys_datalog_input_edb_add_facts(edb, large.facts, large.count, &d) ==
          MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE);
    CHECK(d.limit_kind == MAELYS_DATALOG_LIMIT_INPUT_EDB_TEXT_BYTES && d.limit == 160 &&
          d.observed_count == 183);
    CHECK(!memcmp(copy, arena, bytes));
    OK(maelys_datalog_input_edb_add_facts(edb, seed.facts + 1, seed.count - 1, &d));
    OK(maelys_datalog_input_edb_free(edb));
    release_batch(seed);
    release_batch(large);
    free(copy);
    free(arena);

    const char *variants[] = {"equal", "swap", "absent", "separate", "multi", "duplicate", "reverse"};
    for (size_t i = 0; i < LENGTH(variants); i++) {
        batch_t b = generate(8, 12, variants[i]);
        CHECK(observe(s, form, &b, NULL));
        release_batch(b);
    }
    size_t n = (form == 'H' || pred == 64) ? 16 : 200;
    const char *sequence[] = {"before", "demote", "restore"};
    for (size_t i = 0; i < LENGTH(sequence); i++) {
        batch_t b = generate(n, 0, sequence[i]);
        CHECK(observe(s, form, &b, NULL));
        release_batch(b);
    }
    if (form != 'H') {
        batch_t b = generate(pred, 0, "duplicate");
        /* A duplicate that arrives after a full predicate hits its guard first. */
        CHECK(!observe(s, form, &b, NULL));
        retry(s, form);
        b.variant = "early";
        b.facts[pred] = b.facts[1];
        b.facts[1] = b.facts[0];
        CHECK(observe(s, form, &b, NULL));
        release_batch(b);
    }
}

static maelys_datalog_policy_t *load(const char *source) {
    maelys_datalog_policy_t *p = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    allocation_start();
    OK(maelys_datalog_policy_load_inline("hier", "policy", source, strlen(source), &p, &d));
    allocation_end("load", 0);
    return p;
}

static maelys_datalog_session_storage_plan_t plan(maelys_datalog_policy_t *p,
                                                  maelys_datalog_session_config_t *cfg) {
    maelys_datalog_session_storage_plan_t a = MAELYS_DATALOG_SESSION_PLAN_INIT;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    OK(maelys_datalog_session_storage_requirements_configured(p, 0, cfg, &a, &d));
    CHECK(a.arena_bytes == a.host_bytes + a.backend_bytes + a.explanation_bytes + a.padding_bytes);
    CHECK(a.total_execution_bytes == a.arena_bytes + a.external_backend_bytes + a.external_explanation_bytes);
    return a;
}

static void run(maelys_datalog_policy_t *p, char form, const char *mode, request_t req, int explain,
                int expected) {
    maelys_datalog_session_config_t *cfg = NULL;
    allocation_start();
    OK(maelys_datalog_session_config_create(&cfg));
    allocation_end("config", 0);
    allocation_start();
    if (req.capacity_mask)
        OK(maelys_datalog_session_config_set_resources(cfg, &req));
    unsigned kinds = MAELYS_DATALOG_EXPLAIN_TRUE | MAELYS_DATALOG_EXPLAIN_FALSE;
    void *external = NULL;
    if (explain)
        OK(maelys_datalog_session_config_set_explanation_workspace(cfg, kinds));
    if (explain == 2) {
        size_t bytes = plan(p, cfg).explanation_bytes;
        external = malloc(bytes);
        CHECK(external);
        OK(maelys_datalog_session_config_set_explanation_storage(cfg, kinds, external, bytes));
    }
    maelys_datalog_session_storage_plan_t a = plan(p, cfg);
    CHECK((a.explanation_bytes != 0) == (explain == 1) &&
          (a.external_explanation_bytes != 0) == (explain == 2));
    void *arena = malloc(a.arena_bytes);
    CHECK(arena);
    maelys_datalog_session_t *s = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    OK(maelys_datalog_session_init_configured(arena, a.arena_bytes, p, 0, cfg, &s, &d));
    maelys_datalog_session_resources_t r = MAELYS_DATALOG_RESOURCES_INIT;
    OK(maelys_datalog_session_get_resources(s, &r));
    CHECK(r.input_facts == req.input_facts && r.derived_facts == req.derived_facts &&
          r.symbols == req.symbols && r.text_bytes == req.text_bytes);
    const maelys_datalog_program_t *program = NULL;
    maelys_datalog_program_info_t info;
    OK(maelys_datalog_session_program(s, &program));
    OK(maelys_datalog_program_info(program, &info));
    size_t pred = limit(MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED);
    CHECK(info.max_input_facts == limit(MAELYS_DATALOG_LIMIT_MAX_EDB_FACTS) &&
          info.max_derived_facts == limit(MAELYS_DATALOG_LIMIT_MAX_IDB_FACTS) &&
          info.max_facts_per_predicate == pred);
    printf("plan,%c,%s,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", form, mode, r.input_facts,
           r.derived_facts, r.symbols, r.text_bytes, a.arena_alignment, a.host_bytes, a.backend_bytes,
           a.explanation_bytes, a.padding_bytes, a.arena_bytes, a.external_backend_bytes,
           a.external_explanation_bytes, a.total_execution_bytes);
    allocation_end("plan-and-init", 1);
    allocation_start();
    if (!req.capacity_mask)
        matrix(s, form, r.input_facts, limit(MAELYS_DATALOG_LIMIT_INPUT_EDB_TEXT_BYTES), pred);
    else {
        batch_t b = generate(pred == 64 ? 16 : 200, 32, mode);
        CHECK(observe(s, form, &b, NULL) == expected);
        if (!expected)
            retry(s, form);
        release_batch(b);
    }
    OK(maelys_datalog_session_free(s));
    allocation_end("workload-and-release", 1);
    OK(maelys_datalog_session_config_free(cfg));
    free(arena);
    free(external);
}

int main(void) {
    const maelys_datalog_predicate_t defs[] = {
        MAELYS_DATALOG_EDB("role", 3),     MAELYS_DATALOG_EDB("role_rank", 2),
        MAELYS_DATALOG_EDB("request", 3),  MAELYS_DATALOG_IDB_QUERY("outranks", 3),
        MAELYS_DATALOG_IDB("src_role", 4), MAELYS_DATALOG_IDB("src_rank", 4),
        MAELYS_DATALOG_IDB("dst_role", 4), MAELYS_DATALOG_IDB("dst_rank", 4),
        MAELYS_DATALOG_IDB("hierarchy", 3)};
    const char *atoms[] = {"root"};
    const maelys_datalog_domain_t domain = {"hier", defs, LENGTH(defs), atoms, LENGTH(atoms)};
    OK(maelys_datalog_domain_register(&domain));
    request_t req = MAELYS_DATALOG_RESOURCE_REQUEST_INIT;
    req.input_facts = limit(MAELYS_DATALOG_LIMIT_MAX_EDB_FACTS);
    req.derived_facts = limit(MAELYS_DATALOG_LIMIT_MAX_IDB_FACTS);
    req.symbols = limit(MAELYS_DATALOG_LIMIT_MAX_SYMBOLS);
    req.text_bytes = limit(MAELYS_DATALOG_LIMIT_STRING_POOL_BYTES);
    size_t pred = limit(MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED);
    size_t text = limit(MAELYS_DATALOG_LIMIT_INPUT_EDB_TEXT_BYTES);
    size_t policy, edb, offset, align;
    OK(maelys_datalog_policy_storage_requirements(&policy, &align));
    OK(maelys_datalog_input_edb_storage_requirements(req.input_facts, text, &edb, &align));
    OK(maelys_datalog_input_edb_storage_requirements(1, 0, &offset, &align));
    printf("build,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu,%zu\n", req.input_facts, req.derived_facts,
           pred, req.symbols, req.text_bytes, text, limit(MAELYS_DATALOG_LIMIT_MAX_ARITY),
           limit(MAELYS_DATALOG_LIMIT_MAX_PREDICATES), sizeof(void *), sizeof(fact_t), policy, edb,
           offset - sizeof(fact_t));
    for (size_t i = 0; i < LENGTH(rules); i++) {
        maelys_datalog_policy_t *p = load(rules[i]);
        run(p, "HDS"[i], "default", req, 0, 1);
        if (i == 2) {
            size_t n = pred == 64 ? 16 : 200;
            req.capacity_mask = MAELYS_DATALOG_CAPACITY_ALL;
            req.input_facts = n + 3;
            req.derived_facts = 5;
            req.symbols = n;
            req.text_bytes = n * 33;
            run(p, 'S', "exact", req, 0, 1);
            run(p, 'S', "internal", req, 1, 1);
            run(p, 'S', "external", req, 2, 1);
            request_t less = req;
            less.input_facts--;
            run(p, 'S', "raw", less, 0, 0);
            less = req;
            less.derived_facts--;
            run(p, 'S', "derived", less, 0, 0);
            less = req;
            less.symbols--;
            run(p, 'S', "symbols", less, 0, 0);
            less = req;
            less.text_bytes--;
            run(p, 'S', "text", less, 0, 0);
        }
        OK(maelys_datalog_policy_free(p));
    }
    /* One compiled root occupies a dictionary entry and five bytes.
       The extra rule is false on the synthetic input. */
    char source[1024];
    int length = snprintf(source, sizeof(source), "%s outranks(G,U,U) :- role(G,U,\"root\").", rules[2]);
    CHECK(length > 0 && (size_t)length < sizeof(source));
    maelys_datalog_policy_t *root = load(source);
    req.symbols++;
    req.text_bytes += 5;
    run(root, 'S', "root", req, 0, 1);
    req.text_bytes--;
    run(root, 'S', "root_short", req, 0, 0);
    OK(maelys_datalog_policy_free(root));
    return 0;
}
