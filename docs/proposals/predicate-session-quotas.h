/* SPDX-License-Identifier: MPL-2.0 */
/* A2.1 proposal only. No installed definitions or feature macro.
 * Individual bounds on a shared pool. A2.2 experiments with SMALL reference
 * sessions only. Guaranteed shares are a separate, future opt-in. */
#ifndef MAELYS_DATALOG_PROPOSED_PREDICATE_SESSION_QUOTAS_H
#define MAELYS_DATALOG_PROPOSED_PREDICATE_SESSION_QUOTAS_H
#include <maelys/datalog_resources.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Fixed v1 stride. A future layout requires a different setter. Keys compare
 * by exact name bytes and arity in the selected enabled policy. The bound is
 * inclusive. Zero forbids facts. Omission inherits the profile default
 * (64 SMALL, 256 LARGE). Allowed values are 0..128 SMALL, 0..256 LARGE.
 * A relation may exceed 64 in SMALL without increasing either global pool.
 * LARGE cannot raise its default. See bench/predicate-quotas/README.md. */
typedef struct {
    const char *name;
    size_t arity;
    size_t max_facts;
} maelys_datalog_predicate_quota_v1_t;

/* Atomic replacement. Count zero clears, including (NULL, 0). Copy entries
 * and names before returning. Config, plan and session never borrow the array.
 * Reject NULL config, missing nonempty array, NULL/empty names, arity above
 * MAX_ARITY or duplicate keys with INVALID_ARGUMENT. Above MAX_PREDICATES,
 * a name exceeding 63 bytes or max_facts above the allowed range gives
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
 * identical for absent, cleared or all-default quotas. For non-default limits
 * include a domain-separated versioned sequence of (program index, bound)
 * in index order, omitting defaults, in execution identity only.
 *
 * program_info.max_facts_per_predicate and limit_get(MAX_FACTS_PER_PRED)
 * keep reporting the unconfigured profile value. They cannot predict an
 * opted-in session. Use the accessor below for that session. Consumers of
 * a legacy backend continue to see the same program/build bounds.
 *
 * Storage is bounded at setup. Account for the resolved table in planning,
 * including alignment and caller storage. No heap fallback, per-fact allocation
 * or claimed reduction of reserved bytes. E (raw input), D (all derived facts),
 * symbols and dictionary bytes remain simultaneous, independent ceilings.
 * Individual ceilings reserve no slots. Their sum may exceed E or D.
 * Unused space in either pool remains available to its other relations.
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
