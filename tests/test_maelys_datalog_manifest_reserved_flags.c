/* SPDX-License-Identifier: MPL-2.0 */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1
#endif
#include <maelys/datalog_program.h>
#include "common/maelys_sha256.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);return 1;} } while(0)
#define OK(x) CHECK((x)==MAELYS_DATALOG_STATUS_OK)
static const char source[]="allow(User) :- seed(User).";
static void manifest(char *out,size_t size,int strict,int closed,const char *sha,const char *extra) {
 snprintf(out,size,"{\"policy_set_id\":\"reserved\",\"policy_set_version\":\"1\",\"manifest_version\":\"1\",\"default_profile\":\"enforce\",\"created_for\":\"test\",\"strict_loading\":%s,\"fail_closed\":%s,\"capabilities\":[],\"policies\":[{\"policy_id\":\"valid\",\"domain\":\"reserved_flags\",\"file\":\"valid.dl\",\"sha256\":\"%s\",\"mode\":\"enforce\",\"enabled\":true,\"description\":\"test\",\"queries\":[{\"name\":\"allow\",\"arity\":1}]}%s]}",strict?"true":"false",closed?"true":"false",sha,extra);
}
static int queries(maelys_datalog_policy_t *p) {
 size_t count;OK(maelys_datalog_policy_count(p,&count));CHECK(count==1);
 maelys_datalog_session_t *s;OK(maelys_datalog_session_create(p,0,&s));
 const maelys_datalog_program_t *program;OK(maelys_datalog_session_program(s,&program));
 OK(maelys_datalog_program_query_count(program,&count));CHECK(count==1);
 maelys_datalog_predicate_t q;OK(maelys_datalog_program_query(program,0,&q));CHECK(!strcmp(q.name,"allow") && q.arity==1);
 OK(maelys_datalog_session_free(s));return 0;
}
int main(void) {
 const maelys_datalog_predicate_t defs[]={MAELYS_DATALOG_EDB("seed",1),MAELYS_DATALOG_IDB_QUERY("allow",1),MAELYS_DATALOG_IDB_QUERY("deny",1)};
 const maelys_datalog_domain_t domain={"reserved_flags",defs,3,NULL,0};OK(maelys_datalog_domain_register(&domain));
 char sha[65],json[4096],baseline[65];CHECK(!maelys_sha256_hex((const unsigned char*)source,sizeof(source)-1,sha));
 const maelys_datalog_policy_bundle_entry_t bundle={"valid",source,sizeof(source)-1};
 maelys_datalog_status_t rejected=0;maelys_datalog_diag_code_t code=0;
 for(int flags=0;flags<4;++flags){
  manifest(json,sizeof(json),flags&1,flags&2,sha,"");maelys_datalog_policy_t *p=NULL;
  OK(maelys_datalog_policy_load_manifest_buffer(json,strlen(json),&bundle,1,0,&p,NULL));CHECK(queries(p)==0);
  char fingerprint[65];OK(maelys_datalog_policy_fingerprint(p,fingerprint));if(!flags)strcpy(baseline,fingerprint);else CHECK(!strcmp(baseline,fingerprint));OK(maelys_datalog_policy_free(p));
  const char *bad=",{\"policy_id\":\"bad\",\"domain\":\"reserved_flags\",\"file\":\"bad.dl\",\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"mode\":\"enforce\",\"enabled\":true,\"description\":\"bad\"}";
  manifest(json,sizeof(json),flags&1,flags&2,sha,bad);
  const maelys_datalog_policy_bundle_entry_t two[]={bundle,{"bad",source,sizeof(source)-1}};
  maelys_datalog_diagnostic_t d=MAELYS_DATALOG_DIAGNOSTIC_INIT;p=NULL;
  maelys_datalog_status_t rc=maelys_datalog_policy_load_manifest_buffer(json,strlen(json),two,2,0,&p,&d);CHECK(!p);
  CHECK(rc==MAELYS_DATALOG_STATUS_INVALID_FIELD && d.code==MAELYS_DATALOG_DIAG_MANIFEST_SHA_MISMATCH);
  if(!flags){rejected=rc;code=d.code;}else CHECK(rc==rejected && d.code==code);
 }
 const char *disabled=",{\"policy_id\":\"absent\",\"domain\":\"reserved_flags\",\"file\":\"absent.dl\",\"sha256\":\"0000000000000000000000000000000000000000000000000000000000000000\",\"mode\":\"enforce\",\"enabled\":false,\"description\":\"disabled\"}";
 manifest(json,sizeof(json),0,0,sha,disabled);maelys_datalog_policy_t *p;
 OK(maelys_datalog_policy_load_manifest_buffer(json,strlen(json),&bundle,1,0,&p,NULL));CHECK(queries(p)==0);char fingerprint[65];OK(maelys_datalog_policy_fingerprint(p,fingerprint));CHECK(!strcmp(baseline,fingerprint));OK(maelys_datalog_policy_free(p));
 char folder[]="/tmp/maelys-manifest-flags-XXXXXX";CHECK(mkdtemp(folder));char path[256],file[256];snprintf(path,sizeof(path),"%s/manifest.json",folder);snprintf(file,sizeof(file),"%s/valid.dl",folder);
 FILE *f=fopen(file,"wb");CHECK(f);CHECK(fwrite(source,1,sizeof(source)-1,f)==sizeof(source)-1);CHECK(!fclose(f));f=fopen(path,"wb");CHECK(f);CHECK(fwrite(json,1,strlen(json),f)==strlen(json));CHECK(!fclose(f));
 OK(maelys_datalog_policy_load_manifest(path,0,&p,NULL));CHECK(queries(p)==0);OK(maelys_datalog_policy_free(p));CHECK(!unlink(path)&&!unlink(file)&&!rmdir(folder));
 char extra[1024];snprintf(extra,sizeof(extra),",{\"policy_id\":\"test\",\"domain\":\"reserved_flags\",\"file\":\"test.dl\",\"sha256\":\"%s\",\"mode\":\"test_only\",\"enabled\":true,\"description\":\"test\"}",sha);
 manifest(json,sizeof(json),0,0,sha,extra);maelys_datalog_diagnostic_t d=MAELYS_DATALOG_DIAGNOSTIC_INIT;
 const maelys_datalog_policy_bundle_entry_t two[]={bundle,{"test",source,sizeof(source)-1}};p=NULL;
 CHECK(maelys_datalog_policy_load_manifest_buffer(json,strlen(json),two,2,0,&p,&d)==MAELYS_DATALOG_STATUS_FORBIDDEN);CHECK(!p && d.code==MAELYS_DATALOG_DIAG_MANIFEST_TEST_ONLY_REJECTED);
 puts("manifest reserved booleans: four combinations, atomic rejection, disabled files and test-only PASS");return 0;
}
