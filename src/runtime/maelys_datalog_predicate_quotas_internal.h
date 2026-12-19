/* SPDX-License-Identifier: MPL-2.0 */
#pragma once
/* SMALL experiment only. Internal, not installed or exported by the SDK. */
#include <maelys/datalog_resources.h>

typedef struct {
    const char *name;
    size_t arity;
    size_t max_facts;
} maelys_datalog_predicate_quota_v1_t;

#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
maelys_datalog_status_t maelys_datalog_session_config_set_predicate_quotas_v1(
    maelys_datalog_session_config_t *config,
    const maelys_datalog_predicate_quota_v1_t *entries, size_t count);
#if defined(__GNUC__) || defined(__clang__)
__attribute__((visibility("hidden")))
#endif
maelys_datalog_status_t maelys_datalog_session_predicate_quota_v1(
    const maelys_datalog_session_t *session, const char *name,
    size_t arity, size_t *out_max_facts);
