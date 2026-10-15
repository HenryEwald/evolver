#include "protocol.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

void evg_decoder_init(evg_decoder *d) { memset(d,0,sizeof(*d)); }
void evg_decoder_free(evg_decoder *d)
{ free(d->body); d->body = NULL; }
void evg_header(unsigned char *h, unsigned kind, uint32_t n)
{
  memcpy(h,"EVG1",4); h[4]=0; h[5]=1; h[6]=(unsigned char)kind; h[7]=0;
  h[8]=(unsigned char)(n>>24); h[9]=(unsigned char)(n>>16);
  h[10]=(unsigned char)(n>>8); h[11]=(unsigned char)n;
}
int evg_feed(evg_decoder *d, const void *data, size_t n,
             evg_frame_fn fn, void *ctx)
{
  const unsigned char *p = (const unsigned char *)data;
  if (d->failed) return 0;
  while (n) {
    size_t take;
    if (d->have < EVG_HEADER) {
      take = EVG_HEADER-d->have; if (take>n) take=n;
      memcpy(d->header+d->have,p,take);
      d->have+=take; p+=take; n-=take;
      if (d->have<EVG_HEADER) continue;
      if (memcmp(d->header,"EVG1",4) || d->header[4] ||
          d->header[5]!=1 || d->header[7] ||
          (d->header[6]!=1 && d->header[6]!=2)) goto fail;
      d->kind=d->header[6];
      d->length=((uint32_t)d->header[8]<<24)|((uint32_t)d->header[9]<<16)|
                ((uint32_t)d->header[10]<<8)|d->header[11];
      if (!d->length || (d->kind==1 && d->length>EVG_CONTROL_MAX) ||
          (d->kind==2 && (d->length<=32 || d->length>32+EVG_CHUNK_MAX))) goto fail;
      d->body=(unsigned char *)malloc(d->length);
      if (!d->body) goto fail;
    }
    take=d->length-d->used; if (take>n) take=n;
    memcpy(d->body+d->used,p,take); d->used+=take; p+=take; n-=take;
    if (d->used==d->length) {
      if (!fn(ctx,d->kind,d->body,d->length)) goto fail;
      evg_decoder_free(d); d->have=d->used=d->length=0; d->deadline_ms=0;
    }
  }
  return 1;
fail:
  d->failed=1; evg_decoder_free(d); return 0;
}
int evg_eof(evg_decoder *d)
{
  int ok=!d->failed && d->have==0;
  if (!ok) d->failed=1;
  evg_decoder_free(d); return ok;
}
int evg_tick(evg_decoder *d,uint64_t now)
{
  if(d->failed) return 0;
  if(!d->have) { d->deadline_ms=0; return 1; }
  if(!d->deadline_ms) d->deadline_ms=now+5000;
  if(now>=d->deadline_ms) {
    d->failed=1; evg_decoder_free(d); return 0;
  }
  return 1;
}

/* Reject invalid UTF-8, including overlong forms, surrogates and U+0000. */
static int utf8(const unsigned char *s, size_t n)
{
  size_t i=0;
  while (i<n) {
    unsigned c=s[i++], k, min, value;
    if (!c) return 0;
    if (c<128) continue;
    if (c>=0xc2 && c<=0xdf) { k=1; min=0x80; value=c&31; }
    else if (c>=0xe0 && c<=0xef) { k=2; min=0x800; value=c&15; }
    else if (c>=0xf0 && c<=0xf4) { k=3; min=0x10000; value=c&7; }
    else return 0;
    if (n-i<k) return 0;
    while (k--) { c=s[i++]; if ((c&0xc0)!=0x80) return 0;
      value=(value<<6)|(c&63); }
    if (value<min || value>0x10ffff || (value>=0xd800 && value<=0xdfff)) return 0;
  }
  return 1;
}

/* Strict JSON syntax preflight. cJSON alone accepts some non-JSON numbers
   and embedded NUL escapes. Bounded depth/token count also bounds allocation. */
typedef struct { const unsigned char *p,*end; unsigned tokens; } syntax;
static void space(syntax *s)
{ while (s->p<s->end && (*s->p==' ' || *s->p=='\t' || *s->p=='\r' || *s->p=='\n')) s->p++; }
static int hex4(syntax *s, unsigned *v)
{
  unsigned i; *v=0;
  for(i=0;i<4;i++) {
    unsigned c; if(s->p==s->end) return 0; c=*s->p++;
    if(c>='0' && c<='9') c-='0';
    else if(c>='a' && c<='f') c=c-'a'+10;
    else if(c>='A' && c<='F') c=c-'A'+10;
    else return 0;
    *v=(*v<<4)|c;
  }
  return 1;
}
static int string(syntax *s)
{
  if(s->p==s->end || *s->p++!='"') return 0;
  while(s->p<s->end) {
    unsigned c=*s->p++;
    if(c=='"') return 1;
    if(c<32) return 0;
    if(c=='\\') {
      unsigned v; if(s->p==s->end) return 0; c=*s->p++;
      if(c=='u') {
        if(!hex4(s,&v) || !v || (v>=0xdc00 && v<=0xdfff)) return 0;
        if(v>=0xd800 && v<=0xdbff) {
          if(s->end-s->p<2 || s->p[0]!='\\' || s->p[1]!='u') return 0;
          s->p+=2;
          if(!hex4(s,&v) || v<0xdc00 || v>0xdfff) return 0;
        }
      } else if(!strchr("\"\\/bfnrt",(int)c)) return 0;
    }
  }
  return 0;
}
static int value(syntax *s, unsigned depth)
{
  unsigned c; const unsigned char *start;
  space(s); if(depth>16 || ++s->tokens>2048 || s->p==s->end) return 0;
  c=*s->p;
  if(c=='"') return string(s);
  if(c=='{' || c=='[') {
    if(depth>=16) return 0;
    unsigned close=c=='{'?'}':']'; s->p++; space(s);
    if(s->p<s->end && *s->p==close) { s->p++; return 1; }
    for(;;) {
      if(c=='{') {
        if(++s->tokens>2048 || !string(s)) return 0;
        space(s); if(s->p==s->end || *s->p++!=':') return 0;
      }
      if(!value(s,depth+1)) return 0;
      space(s); if(s->p==s->end) return 0;
      if(*s->p==close) { s->p++; return 1; }
      if(*s->p++!=',') return 0;
      space(s);
    }
  }
  if(c=='t' || c=='f' || c=='n') {
    const char *word=c=='t'?"true":c=='f'?"false":"null";
    size_t n=strlen(word);
    if((size_t)(s->end-s->p)<n || memcmp(s->p,word,n)) return 0;
    s->p+=n; return 1;
  }
  start=s->p;
  if(*s->p=='-') s->p++;
  if(s->p==s->end) return 0;
  if(*s->p=='0') s->p++;
  else {
    if(*s->p<'1' || *s->p>'9') return 0;
    while(s->p<s->end && *s->p>='0' && *s->p<='9') s->p++;
  }
  if(s->p<s->end && *s->p=='.') {
    s->p++; if(s->p==s->end || *s->p<'0' || *s->p>'9') return 0;
    while(s->p<s->end && *s->p>='0' && *s->p<='9') s->p++;
  }
  if(s->p<s->end && (*s->p=='e' || *s->p=='E')) {
    s->p++; if(s->p<s->end && (*s->p=='+' || *s->p=='-')) s->p++;
    if(s->p==s->end || *s->p<'0' || *s->p>'9') return 0;
    while(s->p<s->end && *s->p>='0' && *s->p<='9') s->p++;
  }
  return s->p>start;
}
static int tree(const cJSON *j)
{
  const cJSON *a,*b;
  if(cJSON_IsNumber(j) && !isfinite(j->valuedouble)) return 0;
  if(cJSON_IsString(j) && !utf8((unsigned char *)j->valuestring,strlen(j->valuestring))) return 0;
  for(a=j->child;a;a=a->next) {
    if(cJSON_IsObject(j)) {
      for(b=a->next;b;b=b->next) if(!strcmp(a->string,b->string)) return 0;
    }
    if(!tree(a)) return 0;
  }
  return 1;
}
int evg_uint(const cJSON *j, uint64_t *out)
{
  const char *p; uint64_t n=0;
  if(!cJSON_IsString(j) || !j->valuestring[0]) return 0;
  p=j->valuestring; if(p[0]=='0' && p[1]) return 0;
  while(*p) {
    unsigned v=(unsigned)(*p++-'0');
    if(v>9 || n>(UINT64_MAX-v)/10) return 0;
    n=n*10+v;
  }
  *out=n; return 1;
}
const char *evg_string(const cJSON *j, const char *key)
{ const cJSON *v=cJSON_GetObjectItemCaseSensitive(j,key);
  return cJSON_IsString(v)?v->valuestring:NULL; }
/* Required v1 fields, mirrored by schema.json. Additional optional fields are
   permitted; unknown message families require a new negotiated major version. */
typedef struct { const char *type, *envelope, *payload; } fields;
static const fields contract[] = {
  {"hello", "", "role:s versions:a"},
  {"capabilities", "", "selected_version:n role:s state:s build:s features:a"},
  {"protocol_error", "", "code:s fatal:b"},
  {"submit_input", "request_id:d model_generation:d", "input_context:s text:t chunk_index:d final:b"},
  {"prompt_reply", "request_id:d execution_id:d model_generation:d prompt_id:d", "input_context:s text:t"},
  {"command_started", "request_id:d execution_id:d model_generation:d", "state:s"},
  {"input_needed", "request_id:d execution_id:d model_generation:d prompt_id:d", "input_context:s state:s text:t"},
  {"command_finished", "request_id:d execution_id:d model_generation:d state_revision:d", "outcome:s boundary:s"},
  {"diagnostic", "request_id:d execution_id:d model_generation:d", "severity:s code:s text:t"},
  {"state_invalidated", "model_generation:d state_revision:d", "reason:s"},
  {"state_snapshot", "model_generation:d state_revision:d", "state:s values:o real_format:o"},
  {"geometry_begin", "model_generation:d state_revision:d geometry_revision:d snapshot_id:d", "chunk_count:d byte_count:d encoding:s"},
  {"geometry_end", "model_generation:d state_revision:d geometry_revision:d snapshot_id:d", ""},
  {"query_selection", "request_id:d model_generation:d state_revision:d", "elements:a"},
  {"selection_snapshot", "request_id:d model_generation:d state_revision:d", "elements:a"},
  {"query_state", "request_id:d model_generation:d", ""},
  {"cancel_request", "request_id:d execution_id:d model_generation:d", ""},
  {"cancel_ack", "request_id:d execution_id:d model_generation:d", "status:s"},
  {"shutdown", "", ""}, {"shutdown_ack", "", ""}
};
static int required(const cJSON *j,const char *spec)
{
  while(*spec) {
    char key[64]; size_t n=0; char kind; const cJSON *v; uint64_t number;
    while(*spec && *spec!=':') { if(n+1>=sizeof(key)) return 0; key[n++]=*spec++; }
    key[n]=0; if(*spec++!=':') return 0; kind=*spec++;
    v=cJSON_GetObjectItemCaseSensitive(j,key);
    if((kind=='d' && !evg_uint(v,&number)) ||
       ((kind=='s' || kind=='t') && !cJSON_IsString(v)) ||
       (kind=='t' && strlen(v->valuestring)>EVG_TEXT_MAX) ||
       (kind=='n' && !cJSON_IsNumber(v)) || (kind=='b' && !cJSON_IsBool(v)) ||
       (kind=='a' && !cJSON_IsArray(v)) || (kind=='o' && !cJSON_IsObject(v))) return 0;
    if(*spec==' ') spec++;
  }
  return 1;
}
static int schema(const cJSON *j)
{
  size_t i; const cJSON *p=cJSON_GetObjectItemCaseSensitive(j,"payload");
  const char *type=evg_string(j,"message_type");
  const char *ids[]={"request_id","execution_id","model_generation","state_revision",
                      "geometry_revision","snapshot_id","prompt_id"};
  for(i=0;i<sizeof(ids)/sizeof(ids[0]);i++) {
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(j,ids[i]); uint64_t n;
    if(v && !evg_uint(v,&n)) return 0;
  }
  {
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(p,"text");
    if(v && (!cJSON_IsString(v) || strlen(v->valuestring)>EVG_TEXT_MAX)) return 0;
  }
  if(!strcmp(type,"state_snapshot")) {
    /* Phase-07 state payload freeze; schema.json carries the full shape. */
    const cJSON *values=cJSON_GetObjectItemCaseSensitive(p,"values");
    const cJSON *format=cJSON_GetObjectItemCaseSensitive(p,"real_format");
    if(!required(values,"model_present:b representation:s model_type:s counts:o "
                        "capabilities:o detail_truncated:b") ||
       !required(cJSON_GetObjectItemCaseSensitive(values,"counts"),
                 "vertices:d edges:d facets:d bodies:d facetedges:d "
                 "quantities:d parameters:d") ||
       !required(cJSON_GetObjectItemCaseSensitive(values,"capabilities"),
                 "model_loaded:b thread_count:d real_kind:s max_coordinates:d "
                 "element_id_bits:d") ||
       !required(format,"kind:s bytes:d decimal_digits:d radix:d nan:s "
                        "positive_infinity:s negative_infinity:s")) return 0;
  }
  if(!strcmp(type,"geometry_begin")) {
    /* Phase-08 primitive encoding freeze (D-026).  The named encoding must
       carry the manifest that declares its coordinate space and the
       transformations graphgen already applied; the fixture-only opaque
       stream carries no geometry and needs none.  `evolver-primitives-v2`
       (phase 17, D-056) is the same manifest with a wider facet record: the
       manifest itself declares every record size, so the required keys are
       identical and a reader checks the sizes it was told, not remembered
       ones. */
    const char *encoding=evg_string(p,"encoding");
    if(encoding && (!strcmp(encoding,"evolver-primitives-v1") ||
                    !strcmp(encoding,"evolver-primitives-v2") ||
                    !strcmp(encoding,"evolver-primitives-v3")) &&
       !required(cJSON_GetObjectItemCaseSensitive(p,"manifest"),
           "coordinate_space:s axis_order:s coordinate_type:s approximate:b "
           "representation:s model_type:s torus_display_mode:s "
           "space_dimension:d coordinates_emitted:d transform_count:d "
           "transforms_shown:b header_bytes:d edge_record_bytes:d "
           "facet_record_bytes:d edge_count:d facet_count:d "
           "dropped_nonfinite:d truncated:b transforms_applied:a "
           "view_dimension:d view_matrix:a")) return 0;
  }
  for(i=0;i<sizeof(contract)/sizeof(contract[0]);i++)
    if(!strcmp(type,contract[i].type))
      return required(j,contract[i].envelope) && required(p,contract[i].payload);
  return 0;
}
cJSON *evg_parse(const unsigned char *p, size_t n)
{
  syntax s; cJSON *j; const cJSON *v; uint64_t seq;
  if(!n || n>EVG_CONTROL_MAX || !utf8(p,n)) return NULL;
  s.p=p; s.end=p+n; s.tokens=0;
  if(!value(&s,0)) return NULL;
  space(&s); if(s.p!=s.end) return NULL;
  j=cJSON_ParseWithLength((const char *)p,n);
  if(!j) return NULL;
  v=cJSON_GetObjectItemCaseSensitive(j,"protocol_version");
  if(!cJSON_IsObject(j) || !tree(j) || !cJSON_IsNumber(v) || v->valuedouble!=1 ||
     !evg_string(j,"message_type") || !evg_string(j,"session_id") ||
     strlen(evg_string(j,"session_id"))!=32 ||
     strspn(evg_string(j,"session_id"),"0123456789abcdef")!=32 ||
     !evg_uint(cJSON_GetObjectItemCaseSensitive(j,"sequence"),&seq) || !seq ||
     !cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(j,"payload"))) {
    cJSON_Delete(j); return NULL;
  }
  if(!schema(j)) { cJSON_Delete(j); return NULL; }
  return j;
}
void evg_add_uint(cJSON *j,const char *key,uint64_t n)
{ char text[32]; snprintf(text,sizeof(text),"%llu",(unsigned long long)n);
  cJSON_AddStringToObject(j,key,text); }
cJSON *evg_message(const char *type,const char *session,uint64_t seq)
{
  cJSON *j=cJSON_CreateObject();
  cJSON_AddNumberToObject(j,"protocol_version",1);
  cJSON_AddStringToObject(j,"message_type",type);
  cJSON_AddStringToObject(j,"session_id",session);
  evg_add_uint(j,"sequence",seq);
  cJSON_AddItemToObject(j,"payload",cJSON_CreateObject());
  return j;
}
