/* SPDX-License-Identifier: MPL-2.0 */
/* A2. Review only. No definitions, installation or feature macro in this SDK.
 * A quota restricts a relation within its build profile. It does not partition
 * storage or authorize a larger relation. Raising the build limit needs another
 * proposal covering indexes, scratch space, stack and backend admission. */
#ifndef MAELYS_DATALOG_PROPOSED_PREDICATE_SESSION_QUOTAS_H
#define MAELYS_DATALOG_PROPOSED_PREDICATE_SESSION_QUOTAS_H
#include <maelys/datalog_resources.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Fixed v1 stride. A future layout requires a different setter. Keys compare
 * by exact name bytes and arity in the selected enabled policy. The bound is
 * inclusive. Zero forbids facts. Omission inherits MAX_FACTS_PER_PRED. */
typedef struct {
    const char *name;
    size_t arity;
    size_t max_facts;
} maelys_datalog_predicate_quota_v1_t;

/* Atomic replacement. Count zero clears, including (NULL, 0). Copy entries
 * and names before returning. Config, plan and session never borrow the array.
 * Reject NULL config, missing nonempty array, NULL/empty names, arity above
 * MAX_ARITY or duplicate keys with INVALID_ARGUMENT. Above MAX_PREDICATES,
 * a name exceeding 63 bytes or max_facts above MAX_FACTS_PER_PRED gives
 * PAYLOAD_TOO_LARGE. Validate count before walking the array. Failure retains
 * the previous request. Resource setters and quota setters are independent.
 *
 * Plan, init and create must repeat the same admission against the selected
 * program. With any entries, admit only canonical reference + FIXED. Reject
 * external providers (including wrappers and ABI 5/6/7) and other modes as
 * UNSUPPORTED before invoking provider callbacks, including explicit defaults.
 * Empty requests preserve existing admission. Missing key or wrong arity gives
 * NOT_FOUND. A key with no dynamic EDB or IDB role gives INVALID_FIELD.
 * POLICY_FACT alone has no dynamic quota. QUERY never grants an input role.
 *
 * Resolve by program predicate index, never declaration order of overrides.
 * Snapshot at creation. Do not change program_info, authority, query visibility,
 * resources v1, descriptor layout or ABI. Keep the execution fingerprint
 * identical for absent, cleared or all-default quotas. For stricter limits
 * include a domain-separated versioned sequence of (program index, bound)
 * in index order, omitting defaults, in execution identity only.
 *
 * Storage is bounded at setup. Account for the resolved table in planning,
 * including alignment and caller storage. No heap fallback, per-fact allocation
 * or claimed reduction of reserved bytes. E (raw input), D (all derived facts),
 * symbols and dictionary bytes remain simultaneous, independent ceilings.
 * No sum-of-quotas admission rule and no borrowing from other predicates.
 *
 * Preserve vocabulary checks on append. Apply EDB quotas during solve at the
 * existing relation guard, before duplicate detection on materialization.
 * Retained inputs/windows keep their own raw bounds and canonicalization.
 * Enforce IDB limits on distinct facts across all rules and rounds, including
 * intermediate predicates, before committing a union. Preserve global guards.
 * On overflow report PAYLOAD_TOO_LARGE and the phase, predicate, observed
 * count and effective MAX_FACTS_PER_PRED bound. Never publish a partial result.
 * Preserve committed inputs, cursor/watermark, dictionary, generation, leases
 * and backend state on failed solve, replace, delta or expiry. A retry with
 * smaller input must work without recreating the session. */
MAELYS_DATALOG_API maelys_datalog_status_t
maelys_datalog_session_config_set_predicate_quotas_v1(
    maelys_datalog_session_config_t *config,
    const maelys_datalog_predicate_quota_v1_t *entries, size_t count);

/* Read the effective relation bound, including inherited defaults, independently
 * of available E/D headroom. Same key errors as admission. NULL arguments give
 * INVALID_ARGUMENT. Leave output untouched on error. No allocation. External
 * sessions without a negotiated relation contract return UNSUPPORTED. */
MAELYS_DATALOG_API maelys_datalog_status_t
maelys_datalog_session_predicate_quota_v1(
    const maelys_datalog_session_t *session, const char *name,
    size_t arity, size_t *out_max_facts);
#ifdef __cplusplus
}
#endif
#endif
