/* SPDX-License-Identifier: MPL-2.0 */
/* Synthetic integers and invented rules. No application data or source.
 * Compile the same consumer on the old SDKs without CONFIGURE_SMALL. */
#include <maelys/datalog.h>
#include <maelys/datalog_builders.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef CONFIGURE_SMALL
#include "src/runtime/maelys_datalog_predicate_quotas_internal.h"
#endif
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "replay line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define OK(x) CHECK((x) == MAELYS_DATALOG_STATUS_OK)
static const maelys_datalog_predicate_t preds[] = {
    MAELYS_DATALOG_EDB("group",1), MAELYS_DATALOG_EDB("member",2),
    MAELYS_DATALOG_EDB("role",3), MAELYS_DATALOG_EDB("invited",2),
    MAELYS_DATALOG_EDB("banned",2), MAELYS_DATALOG_EDB("muted",2),
    MAELYS_DATALOG_EDB("setting",3), MAELYS_DATALOG_EDB("blocked",2),
    MAELYS_DATALOG_EDB("request",4), MAELYS_DATALOG_IDB("outranks",3),
    MAELYS_DATALOG_IDB_QUERY("allow",4), MAELYS_DATALOG_IDB_QUERY("deliver",1)
};
static const char source[] =
    "outranks(G,U,D):-request(G,U,A,D),role(G,U,R),role(G,D,S),R>S. "
    "allow(G,U,A,D):-request(G,U,A,D),group(G),setting(G,1,1),"
    "member(G,U),outranks(G,U,D),not(muted(G,U)),not(banned(G,U)). "
    "deliver(X):-allow(G,U,A,D),member(G,X),not(blocked(X,U)),not(banned(G,X)).";
static maelys_datalog_fact_t facts[300];
static size_t n;
static void append(const char *name, size_t arity, int a, int b, int c, int d) {
    int v[] = {a,b,c,d};
    CHECK(n < sizeof(facts)/sizeof(*facts));
    maelys_datalog_fact_t *f = facts + n++;
    f->predicate = name;
    f->arity = arity;
    for (size_t i = 0; i < arity; ++i) {
        f->terms[i].kind = MAELYS_DATALOG_VALUE_INTEGER;
        f->terms[i].as.integer = v[i];
    }
}
static void replay(maelys_datalog_session_t *s, int members, int admins, int noise,
                   int deny, int ceiling) {
    n = 0;
    append("group",1,1,0,0,0);
    append("setting",3,1,1,1,0);
    for (int i = 1; i <= members; ++i) {
        append("member",2,1,i,0,0);
        append("role",3,1,i,i == 1 ? 3 : (i <= admins+1 ? 2 : 1),0);
    }
    if (noise) {
        append("invited",2,1,201,0,0);
        append("banned",2,1,202,0,0);
        append("muted",2,1,203,0,0);
        append("blocked",2,3,1,0,0);
    }
    append("request",4,1,deny ? members : 1,7,deny ? 1 : members);
    maelys_datalog_result_t *r = NULL;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_session_solve(s,facts,n,&r,&d);
    printf("%d/%d/%d/%d ",members,admins,noise,deny);
    if (members > ceiling) {
        CHECK(rc == MAELYS_DATALOG_STATUS_PAYLOAD_TOO_LARGE && !r);
        CHECK(d.limit_kind == MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED);
        CHECK(d.limit == (size_t)ceiling && d.observed_count == (size_t)ceiling+1);
        printf("FULL %zu/%zu\n",d.observed_count,d.limit);
        return;
    }
    if (rc) fprintf(stderr,"%d %s\n",rc,d.message);
    CHECK(!rc && r);
    maelys_datalog_fact_view_t out[256];
    size_t len;
    OK(maelys_datalog_result_enumerate(r,"allow",4,out,256,&len));
    CHECK(len == (size_t)!deny);
    printf("allow=%zu",len);
    if (len) for (int i = 0; i < 4; ++i) {
        CHECK(out[0].terms[i].as.integer == facts[n-1].terms[i].as.integer);
        printf("/%lld",(long long)out[0].terms[i].as.integer);
    }
    OK(maelys_datalog_result_enumerate(r,"deliver",1,out,256,&len));
    CHECK(len == (size_t)(deny ? 0 : members-noise));
    printf(" deliver=%zu",len);
    for (size_t i = 0; i < len; ++i) {
        CHECK(out[i].terms[0].as.integer == (int)i+1+(noise && i >= 2));
        printf("/%lld",(long long)out[i].terms[0].as.integer);
    }
    puts("");
    OK(maelys_datalog_result_free(r));
}
int main(void) {
    const maelys_datalog_domain_t domain = {"quota_replay",preds,sizeof(preds)/sizeof(*preds),NULL,0};
    OK(maelys_datalog_domain_register(&domain));
    maelys_datalog_policy_t *p;
    maelys_datalog_diagnostic_t d = MAELYS_DATALOG_DIAGNOSTIC_INIT;
    int rc = maelys_datalog_policy_load_inline(domain.name,"synthetic",source,strlen(source),&p,&d);
    if (rc) fprintf(stderr,"%d %s\n",rc,d.message);
    CHECK(!rc);
    maelys_datalog_session_config_t *c;
    OK(maelys_datalog_session_config_create(&c));
    size_t ceiling;
    OK(maelys_datalog_limit_get(MAELYS_DATALOG_LIMIT_MAX_FACTS_PER_PRED,&ceiling));
#ifdef CONFIGURE_SMALL
    CHECK(ceiling == 64);
    const maelys_datalog_predicate_quota_v1_t q[] = {
        {"member",2,128},{"role",3,128},{"deliver",1,128},{"request",4,1}
    };
    OK(maelys_datalog_session_config_set_predicate_quotas_v1(c,q,4));
    ceiling = 128;
#endif
    maelys_datalog_session_t *s;
    OK(maelys_datalog_session_create_configured(p,0,c,&s));
    OK(maelys_datalog_session_config_free(c));
    const int cases[][3] = {{64,0,0},{65,0,0},{128,0,0},{128,2,0},{128,63,0},
                            {128,2,1},{129,0,0},{64,0,0}};
    for (size_t i = 0; i < sizeof(cases)/sizeof(*cases); ++i)
        for (int deny = 0; deny <= 1; ++deny)
            replay(s,cases[i][0],cases[i][1],cases[i][2],deny,(int)ceiling);
    OK(maelys_datalog_session_free(s));
    OK(maelys_datalog_policy_free(p));
    return 0;
}
