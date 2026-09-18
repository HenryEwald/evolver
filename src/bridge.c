/* Interpreter owner adapter. Receiver/writer touch transport bookkeeping only.
   No recovery jump, parser call, or web access occurs on a transport thread. */
#ifdef WIN32
#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>
#include <shellapi.h>
#endif
#include "include.h"
#include "../gui/protocol/protocol.h"
#include "geomsnap.h"
#include <float.h>
#ifndef WIN32
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <unistd.h>
#endif

#ifdef WIN32
typedef SOCKET bridge_socket;
static CRITICAL_SECTION mutex;
static CONDITION_VARIABLE changed;
#define LOCK() EnterCriticalSection(&mutex)
#define UNLOCK() LeaveCriticalSection(&mutex)
#define WAKE() WakeAllConditionVariable(&changed)
#define WAIT() SleepConditionVariableCS(&changed,&mutex,INFINITE)
#define CLOSESOCKET(s) closesocket(s)
#define THREAD_RESULT DWORD WINAPI
#define THREAD_RETURN return 0
static HANDLE receiver_handle,writer_handle;
#else
typedef int bridge_socket;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
#define LOCK() pthread_mutex_lock(&mutex)
#define UNLOCK() pthread_mutex_unlock(&mutex)
#define WAKE() pthread_cond_broadcast(&changed)
#define WAIT() pthread_cond_wait(&changed,&mutex)
#define CLOSESOCKET(s) close(s)
#define THREAD_RESULT void *
#define THREAD_RETURN return NULL
static pthread_t receiver_handle,writer_handle;
#endif
static struct {
  bridge_socket socket;
  char session[33];
  uint64_t in_seq,out_seq,request,execution,generation,revision,prompt;
  uint64_t geometry,snapshot;
  int negotiated,failed,shutdown,closing,active,error,ready,pending,assembling,model_initialized;
  int cancel_pending,cancelled;
  int query_pending;
  uint64_t query_request;
  const char *boundary,*context;
  char input[EVG_INPUT_MAX+1];
  size_t size,position;
  unsigned index;
  uint64_t input_deadline;
  char *queue[128];
  size_t qlen[128];
  unsigned qkind[128];
  unsigned head,count;
  size_t queued_bytes;
} bridge;

static uint64_t now_ms(void)
{
#ifdef WIN32
  return GetTickCount64();
#else
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC,&t);
  return (uint64_t)t.tv_sec*1000+t.tv_nsec/1000000;
#endif
}
static void fail_locked(void)
{ bridge.failed=1; shutdown(bridge.socket,2); WAKE(); }
static cJSON *body(cJSON *j)
{ return cJSON_GetObjectItemCaseSensitive(j,"payload"); }
/* Called with mutex held. All sequenced frames are drained by one writer.
   Exceeding the bounded queue fails closed; model owner never blocks in send. */
static void emit_locked(cJSON *j)
{
  char *s=cJSON_PrintUnformatted(j);
  size_t n=s?strlen(s):0;
  const char *type=evg_string(j,"message_type");
  int ordinary=type && !strcmp(type,"state_invalidated");
  cJSON_Delete(j);
  if(!s || n>EVG_CONTROL_MAX || bridge.count==128 ||
      bridge.queued_bytes+n>4*1024*1024 ||
      (ordinary && (bridge.count>=112 || bridge.queued_bytes+n>4*1024*1024-65536))) {
    cJSON_free(s); fail_locked(); return;
  }
  bridge.queue[(bridge.head+bridge.count)%128]=s;
  bridge.qlen[(bridge.head+bridge.count)%128]=n;
  bridge.qkind[(bridge.head+bridge.count)%128]=1;
  bridge.count++; bridge.queued_bytes+=n; WAKE();
}
static cJSON *event_locked(const char *type,int execution)
{
  cJSON *j=evg_message(type,bridge.session,++bridge.out_seq);
  if(execution) {
    evg_add_uint(j,"request_id",bridge.request);
    evg_add_uint(j,"execution_id",bridge.execution);
    evg_add_uint(j,"model_generation",bridge.generation);
  }
  return j;
}
static void start_locked(void)
{
  cJSON *j;
  bridge.active=1; bridge.ready=0; bridge.error=0;
  bridge.cancel_pending=bridge.cancelled=0; bridge.execution++;
  j=event_locked("command_started",1);
  cJSON_AddStringToObject(body(j),"state","RUNNING"); emit_locked(j);
}
/* ---- Authoritative state (phase 07) -------------------------------------
   Everything below runs on the interpreter owner at a declared safe boundary
   and reads web through the ordinary accessors only. Nothing here parses or
   evaluates Evolver source, and nothing calls recalc(), calc_content() or any
   other routine that would advance the solver, so inspection cannot change
   numerical behavior. Where the engine stored values predate the last
   mutation the snapshot says so with a staleness flag instead of quietly
   recomputing them; the GUI must ask the user for an explicit recalculation.
   REALs leave as round-trippable decimal strings with explicit non-finite
   spellings, so a display round trip cannot alter a value. */

#ifdef LONGDOUBLE
#define BRIDGE_REAL_KIND "long double"
#define BRIDGE_MANT_DIG LDBL_MANT_DIG
#define BRIDGE_REAL_FORMAT "%.*Lg"
#else
#ifdef FLOAT
#define BRIDGE_REAL_KIND "float"
#define BRIDGE_MANT_DIG FLT_MANT_DIG
#define BRIDGE_REAL_FORMAT "%.*g"
#else
#define BRIDGE_REAL_KIND "double"
#define BRIDGE_MANT_DIG DBL_MANT_DIG
#define BRIDGE_REAL_FORMAT "%.*g"
#endif
#endif
/* ceil(1 + p*log10(2)) significant digits round-trip a radix-2 significand
   of p bits: 17 for IEEE double, 21 for the x87 80-bit long double. */
#define BRIDGE_REAL_DIGITS ((int)(BRIDGE_MANT_DIG*0.30103)+2)

/* The strict preflight allows 2048 JSON values plus keys and 65536 payload
   bytes per frame, so the detail lists are bounded and declare truncation
   rather than growing a frame the peer must reject. */
#define BRIDGE_LIST_TOKENS 1500
#define BRIDGE_LIST_BYTES 40000
struct bridge_budget { long tokens,bytes; int truncated; };
static int bridge_spend(struct bridge_budget *b,long tokens,long bytes)
{
  if(b->tokens<tokens || b->bytes<bytes) { b->truncated=1; return 0; }
  b->tokens-=tokens; b->bytes-=bytes; return 1;
}
static void bridge_real_text(REAL v,char *out,size_t n)
{
  /* v!=v isolates NaN; v+v==v with v!=0 isolates the infinities. */
  if(v!=v) { strcpy(out,"nan"); return; }
  if(v!=(REAL)0 && v+v==v) { strcpy(out,v>(REAL)0?"+inf":"-inf"); return; }
  snprintf(out,n,BRIDGE_REAL_FORMAT,BRIDGE_REAL_DIGITS,v);
}
static void add_real(cJSON *o,const char *key,REAL v)
{
  char text[64];
  bridge_real_text(v,text,sizeof(text));
  cJSON_AddStringToObject(o,key,text);
}
static void add_count(cJSON *o,const char *key,long n)
{
  char text[32];
  snprintf(text,sizeof(text),"%ld",n<0?0L:n);
  cJSON_AddStringToObject(o,key,text);
}
static void add_id(cJSON *o,const char *key,element_id id)
{
  char text[32];
  snprintf(text,sizeof(text),"%llu",(unsigned long long)id);
  cJSON_AddStringToObject(o,key,text);
}
/* A user parameter is dump.c PARAMETER/OPTIMIZING_PARAMETER predicate. */
static int bridge_is_parameter(struct global *g)
{
  return (g->flags & ORDINARY_PARAM) &&
      !(g->flags & (INTERNAL_NAME|QUANTITY_TYPES|METHOD_TYPES|GLOB_LOCALVAR|
                    ARRAY_PARAM|FILE_VALUES|CONSTRAINT_NAME|BOUNDARY_NAME|
                    FUNCTION_NAME|PROCEDURE_NAME|DYNAMIC_LOAD_FUNC));
}
static long bridge_parameter_count(void)
{
  int i; long n=0;
  for(i=0;i<web.global_count;i++) if(bridge_is_parameter(globals(i))) n++;
  return n;
}
/* Whether the stored quantity/volume values predate the last mutation. This
   mirrors the test show_volumes() uses to decide it must recalculate, but
   only reports it: a snapshot never triggers calc_content(). */
static int bridge_values_stale(void)
{
  int k;
  if(fixed_volume_timestamp<global_timestamp) return 1;
  if(info_volume_timestamp<global_timestamp) return 1;
  for(k=0;k<gen_quant_count;k++) {
    struct gen_quant *q=GEN_QUANT(k);
    if(q->flags & Q_DELETED) continue;
    if(!(q->flags & (Q_FIXED|Q_INFO|Q_ENERGY))) continue;
    if(q->timestamp<global_timestamp) return 1;
  }
  return 0;
}
/* Capability enablement. Build features come from the options actually
   compiled in; model features come from web, each with the source guard that
   makes the operation unavailable. Never a hard-coded list. */
static void add_capabilities(cJSON *values,int loaded)
{
  cJSON *caps=cJSON_AddObjectToObject(values,"capabilities");
  int simplex=loaded && web.representation==SIMPLEX;
  cJSON_AddBoolToObject(caps,"model_loaded",loaded?1:0);
#ifdef METIS
  cJSON_AddBoolToObject(caps,"metis_partitioning",loaded?1:0);
#else
  cJSON_AddBoolToObject(caps,"metis_partitioning",0);
#endif
#if defined(PTHREADS) || defined(WINTHREADS)
  cJSON_AddBoolToObject(caps,"threads",1);
#else
  cJSON_AddBoolToObject(caps,"threads",0);
#endif
  add_count(caps,"thread_count",(long)nprocs);
#ifdef EVOLVER_HEADLESS
  cJSON_AddBoolToObject(caps,"screen_graphics",0);
#else
  cJSON_AddBoolToObject(caps,"screen_graphics",1);
#endif
  add_count(caps,"max_coordinates",(long)MAXCOORD);
  cJSON_AddStringToObject(caps,"real_kind",BRIDGE_REAL_KIND);
  add_count(caps,"element_id_bits",(long)(8*sizeof(element_id)));
  cJSON_AddBoolToObject(caps,"named_quantities",loaded && gen_quant_count>0);
  cJSON_AddBoolToObject(caps,"body_volumes",loaded && web.bodycount>0);
  cJSON_AddBoolToObject(caps,"torus",loaded && web.torus_flag);
  cJSON_AddBoolToObject(caps,"symmetry_group",loaded && web.symmetry_flag);
  /* command.c G */
  cJSON_AddBoolToObject(caps,"gravity",loaded && !simplex);
  /* command.c M */
  cJSON_AddBoolToObject(caps,"model_order_change",loaded && !simplex);
  /* command.c O */
  cJSON_AddBoolToObject(caps,"edge_popping",loaded && !simplex);
  /* command.c o */
  cJSON_AddBoolToObject(caps,"vertex_popping",loaded && !simplex);
  /* command.c w */
  cJSON_AddBoolToObject(caps,"triangle_weeding",loaded && !simplex);
  /* command.c K */
  cJSON_AddBoolToObject(caps,"skinny_subdivide",loaded && !simplex);
  /* command.c n */
  cJSON_AddBoolToObject(caps,"notching",loaded && !simplex);
  /* command.c y */
  cJSON_AddBoolToObject(caps,"torus_duplication",
      loaded && !simplex && web.torus_flag);
  /* veravg.c:114 */
  cJSON_AddBoolToObject(caps,"vertex_averaging",loaded && !simplex);
  /* trirevis.c:595 */
  cJSON_AddBoolToObject(caps,"areaweed",loaded && !simplex);
  /* modify.c:597 */
  cJSON_AddBoolToObject(caps,"edge_divide",loaded && !simplex);
  /* modify.c:1385 */
  cJSON_AddBoolToObject(caps,"rebody",loaded && !simplex);
}
static void add_bodies(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"bodies");
  body_id b_id;
  long listed=0;
  if(!web.bodycount) { add_count(values,"bodies_listed",0); return; }
  FOR_ALL_BODIES(b_id) {
    cJSON *entry;
    ATTR attr;
    if(equal_id(b_id,web.outside_body)) continue; /* as show_volumes() does */
    if(!bridge_spend(budget,21,200)) break;
    attr=get_battr(b_id);
    entry=cJSON_CreateObject();
    add_id(entry,"id",b_id);
    add_count(entry,"ordinal",(long)ordinal(b_id)+1);
    add_real(entry,"volume",get_body_volume(b_id));
    add_real(entry,"pressure",get_body_pressure(b_id));
    add_real(entry,"target_volume",get_body_fixvol(b_id));
    add_real(entry,"volconst",get_body_volconst(b_id));
    cJSON_AddBoolToObject(entry,"fixed_volume",(attr & FIXEDVOL)?1:0);
    cJSON_AddBoolToObject(entry,"prescribed_pressure",(attr & PRESSURE)?1:0);
    cJSON_AddItemToArray(list,entry); listed++;
  }
  add_count(values,"bodies_listed",listed);
}
static void add_parameters(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"parameters");
  int i; long listed=0;
  for(i=0;i<web.global_count;i++) {
    struct global *g=globals(i);
    cJSON *entry;
    if(!bridge_is_parameter(g)) continue;
    if(!bridge_spend(budget,17,(long)strlen(g->name)+180)) break;
    entry=cJSON_CreateObject();
    cJSON_AddStringToObject(entry,"name",g->name);
    if(g->flags & STRINGVAL) {
      cJSON_AddStringToObject(entry,"type","string");
      cJSON_AddStringToObject(entry,"text",
          g->value.string?g->value.string:"");
    } else {
      cJSON_AddStringToObject(entry,"type",
          (g->flags & INTVAL)?"integer":"real");
      add_real(entry,"value",g->value.real);
    }
    cJSON_AddBoolToObject(entry,"optimizing",
        (g->flags & OPTIMIZING_PARAMETER)?1:0);
    cJSON_AddBoolToObject(entry,"read_only",(g->flags & READONLY)?1:0);
    cJSON_AddBoolToObject(entry,"forces_recalc",
        (g->flags & RECALC_PARAMETER)?1:0);
    cJSON_AddItemToArray(list,entry); listed++;
  }
  add_count(values,"parameters_listed",listed);
}
static void add_quantities(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"quantities");
  int k; long listed=0;
  for(k=0;k<gen_quant_count;k++) {
    struct gen_quant *q=GEN_QUANT(k);
    cJSON *entry;
    if(q->flags & Q_DELETED) continue;
    if(!bridge_spend(budget,25,(long)strlen(q->name)+240)) break;
    entry=cJSON_CreateObject();
    cJSON_AddStringToObject(entry,"name",q->name);
    add_count(entry,"index",(long)k);
    cJSON_AddStringToObject(entry,"kind",
        (q->flags & Q_FIXED)?"fixed":
        (q->flags & Q_CONSERVED)?"conserved":
        (q->flags & Q_ENERGY)?"energy":
        (q->flags & Q_INFO)?"info":"other");
    add_real(entry,"value",q->value);
    add_real(entry,"target",q->target);
    add_real(entry,"modulus",q->modulus);
    add_real(entry,"pressure",q->pressure);
    cJSON_AddBoolToObject(entry,"default_quantity",
        (q->flags & DEFAULT_QUANTITY)?1:0);
    cJSON_AddBoolToObject(entry,"stale",q->timestamp<global_timestamp);
    cJSON_AddItemToArray(list,entry); listed++;
  }
  add_count(values,"quantities_listed",listed);
}
/* Called by the owner with the mutex held. query is the request ID of a
   query_state being answered, or zero for an ordinary boundary publication.
   A snapshot is one control frame, so no partial snapshot can be observed. */
static void snapshot_locked(const char *state,uint64_t query)
{
  cJSON *j,*p,*values,*format,*counts;
  struct bridge_budget budget;
  int loaded=!strcmp(state,"READY_MAIN") || !strcmp(state,"READY_GRAPHICS");
  budget.tokens=BRIDGE_LIST_TOKENS; budget.bytes=BRIDGE_LIST_BYTES;
  budget.truncated=0;
  j=event_locked("state_snapshot",0);
  evg_add_uint(j,"model_generation",bridge.generation);
  evg_add_uint(j,"state_revision",bridge.revision);
  if(query) evg_add_uint(j,"request_id",query);
  p=body(j);
  cJSON_AddStringToObject(p,"state",state);
  format=cJSON_AddObjectToObject(p,"real_format");
  cJSON_AddStringToObject(format,"kind",BRIDGE_REAL_KIND);
  add_count(format,"bytes",(long)sizeof(REAL));
  add_count(format,"decimal_digits",(long)BRIDGE_REAL_DIGITS);
  add_count(format,"radix",(long)FLT_RADIX);
  cJSON_AddStringToObject(format,"nan","nan");
  cJSON_AddStringToObject(format,"positive_infinity","+inf");
  cJSON_AddStringToObject(format,"negative_infinity","-inf");
  values=cJSON_AddObjectToObject(p,"values");
  cJSON_AddBoolToObject(values,"model_present",loaded?1:0);
  cJSON_AddStringToObject(values,"representation",
      !loaded?"none":
      web.representation==STRING?"string":
      web.representation==SOAPFILM?"soapfilm":
      web.representation==SIMPLEX?"simplex":"unknown");
  cJSON_AddStringToObject(values,"model_type",
      !loaded?"none":
      web.modeltype==LINEAR?"linear":
      web.modeltype==QUADRATIC?"quadratic":
      web.modeltype==LAGRANGE?"lagrange":"unknown");
  counts=cJSON_AddObjectToObject(values,"counts");
  add_count(counts,"vertices",loaded?web.skel[VERTEX].count:0);
  add_count(counts,"edges",loaded?web.skel[EDGE].count:0);
  add_count(counts,"facets",loaded?web.skel[FACET].count:0);
  add_count(counts,"bodies",loaded?web.skel[BODY].count:0);
  add_count(counts,"facetedges",loaded?web.skel[FACETEDGE].count:0);
  add_count(counts,"quantities",loaded?(long)gen_quant_count:0);
  add_count(counts,"parameters",loaded?bridge_parameter_count():0);
  if(loaded) {
    add_count(values,"lagrange_order",(long)web.lagrange_order);
    add_count(values,"space_dimension",(long)web.sdim);
    add_count(values,"surface_dimension",(long)web.dimension);
    add_real(values,"total_energy",web.total_energy);
    add_real(values,"total_area",web.total_area);
    add_real(values,"scale",web.scale);
    add_real(values,"ambient_pressure",web.pressure);
    add_real(values,"constraint_tolerance",web.tolerance);
    cJSON_AddBoolToObject(values,"volumes_current",web.vol_flag?1:0);
    cJSON_AddBoolToObject(values,"values_stale",bridge_values_stale());
    add_bodies(values,&budget);
    add_parameters(values,&budget);
    add_quantities(values,&budget);
  }
  cJSON_AddBoolToObject(values,"detail_truncated",budget.truncated);
  add_capabilities(values,loaded);
  emit_locked(j);
}
/* ---- Geometry snapshots (phase 08) ---------------------------------------
   The capture itself is in geomsnap.c and runs on the interpreter owner
   inside the ordinary graphgen() pipeline.  Publication happens here, only
   at the same READY_MAIN/NO_MODEL owner boundary the state snapshot uses,
   and only for a capture that completed: a recoverable error inside
   graphgen() never sets geom_snap.complete, so a partial capture has no
   route to the wire.  An execution that ended in error or cancellation
   drops its capture too, because its geometry may not match the boundary
   state it would be published beside. */

/* Queue one binary geometry chunk.  Unlike control frames, a whole snapshot
   can be 256 chunks, so the owner waits for queue room instead of failing
   closed.  It is already idle at its boundary, and a failed or closing
   session releases it. */
static int emit_chunk_locked(const unsigned char *data,size_t n,
    uint64_t snapshot,unsigned index,unsigned count)
{
  unsigned char *frame; uint64_t seq; int i;
  while(bridge.count>=96 && !bridge.failed && !bridge.closing) WAIT();
  if(bridge.failed || bridge.closing) return 0;
  frame=(unsigned char *)cJSON_malloc(32+n);
  if(!frame) { fail_locked(); return 0; }
  seq=++bridge.out_seq;
  for(i=0;i<8;i++) frame[i]=(unsigned char)((seq>>(56-8*i))&0xFF);
  for(i=0;i<8;i++) frame[8+i]=(unsigned char)((bridge.generation>>(56-8*i))&0xFF);
  for(i=0;i<8;i++) frame[16+i]=(unsigned char)((snapshot>>(56-8*i))&0xFF);
  for(i=0;i<4;i++) frame[24+i]=(unsigned char)((index>>(24-8*i))&0xFF);
  for(i=0;i<4;i++) frame[28+i]=(unsigned char)((count>>(24-8*i))&0xFF);
  memcpy(frame+32,data,n);
  bridge.queue[(bridge.head+bridge.count)%128]=(char *)frame;
  bridge.qlen[(bridge.head+bridge.count)%128]=32+n;
  bridge.qkind[(bridge.head+bridge.count)%128]=2;
  bridge.count++; bridge.queued_bytes+=32+n; WAKE();
  return 1;
}
static void geometry_envelope(cJSON *j,uint64_t snapshot)
{
  evg_add_uint(j,"model_generation",bridge.generation);
  evg_add_uint(j,"state_revision",bridge.revision);
  evg_add_uint(j,"geometry_revision",bridge.geometry);
  evg_add_uint(j,"snapshot_id",snapshot);
}
/* The manifest names the coordinate space and every transformation graphgen
   already applied, so the GUI camera is the only thing left to apply and no
   transformation is repeated.  It also states that these are rendering
   primitives: authoritative numbers come from the phase-07 state route. */
static void geometry_manifest(cJSON *p)
{
  cJSON *m=cJSON_AddObjectToObject(p,"manifest"),*applied;
  cJSON_AddStringToObject(m,"coordinate_space","model_display");
  cJSON_AddStringToObject(m,"axis_order","model");
  cJSON_AddStringToObject(m,"coordinate_type","float64_be");
  cJSON_AddBoolToObject(m,"approximate",1);
  cJSON_AddStringToObject(m,"representation",geom_snap.representation);
  cJSON_AddStringToObject(m,"model_type",geom_snap.model_type);
  cJSON_AddStringToObject(m,"torus_display_mode",geom_snap.torus_mode);
  add_count(m,"space_dimension",(long)geom_snap.space_dimension);
  /* Components copied out of the model.  Every point record still holds three
     coordinates; the rest are zero-filled, and components past the third are
     dropped, which is part of what makes this a rendering approximation. */
  add_count(m,"coordinates_emitted",(long)geom_snap.coordinates_emitted);
  add_count(m,"transform_count",(long)geom_snap.transform_count);
  cJSON_AddBoolToObject(m,"transforms_shown",geom_snap.transforms_shown?1:0);
  add_count(m,"header_bytes",(long)GEOM_HEADER_BYTES);
  add_count(m,"edge_record_bytes",(long)GEOM_EDGE_BYTES);
  add_count(m,"facet_record_bytes",(long)GEOM_FACET_BYTES);
  add_count(m,"edge_count",(long)geom_snap.edges);
  add_count(m,"facet_count",(long)geom_snap.facets);
  add_count(m,"dropped_nonfinite",(long)geom_snap.dropped);
  cJSON_AddBoolToObject(m,"truncated",(geom_snap.flags&GEOM_F_TRUNCATED)?1:0);
  applied=cJSON_AddArrayToObject(m,"transforms_applied");
  cJSON_AddItemToArray(applied,cJSON_CreateString("homogeneous_normalize"));
  cJSON_AddItemToArray(applied,cJSON_CreateString("tessellation"));
  if(geom_snap.flags&GEOM_F_COPIES)
    cJSON_AddItemToArray(applied,cJSON_CreateString("view_transform_copies"));
  if(geom_snap.flags&GEOM_F_TORUS)
    cJSON_AddItemToArray(applied,cJSON_CreateString("torus_wrap"));
  if(geom_snap.flags&GEOM_F_CLIP)
    cJSON_AddItemToArray(applied,cJSON_CreateString("clip_view"));
  if(geom_snap.flags&GEOM_F_SLICE)
    cJSON_AddItemToArray(applied,cJSON_CreateString("slice_view"));
}
static void publish_geometry_locked(void)
{
  cJSON *j,*p; size_t offset; unsigned index,count; uint64_t snapshot;
  if(!geom_snap.complete || !geom_snap.size) { geom_snapshot_discard(); return; }
  if(geom_snap.size>EVG_GEOMETRY_MAX) { geom_snapshot_discard(); return; }
  count=(unsigned)((geom_snap.size+EVG_CHUNK_MAX-1)/EVG_CHUNK_MAX);
  if(!count || count>EVG_CHUNKS_MAX) { geom_snapshot_discard(); return; }
  bridge.geometry++; snapshot=++bridge.snapshot;
  j=event_locked("geometry_begin",0);
  geometry_envelope(j,snapshot);
  p=body(j);
  add_count(p,"chunk_count",(long)count);
  add_count(p,"byte_count",(long)geom_snap.size);
  cJSON_AddStringToObject(p,"encoding",GEOM_ENCODING);
  geometry_manifest(p);
  emit_locked(j);
  for(index=0,offset=0;index<count;index++,offset+=EVG_CHUNK_MAX) {
    size_t n=geom_snap.size-offset;
    if(n>EVG_CHUNK_MAX) n=EVG_CHUNK_MAX;
    if(!emit_chunk_locked(geom_snap.bytes+offset,n,snapshot,index,count)) {
      geom_snapshot_discard(); return; /* no geometry_end: never committed */
    }
  }
  j=event_locked("geometry_end",0);
  geometry_envelope(j,snapshot);
  emit_locked(j);
  geom_snapshot_discard();
}
/* Called by the headless display() hook, on the interpreter owner, inside the
   ordinary graphgen() pipeline.  Capture only; publication waits for the
   boundary so the GUI never sees geometry from a half-executed command. */
void bridge_geometry(void)
{
  geom_snapshot_capture();
}
static int number(const cJSON *j,const char *key,uint64_t *n)
{ return evg_uint(cJSON_GetObjectItemCaseSensitive(j,key),n); }
/* A well formed request the owner cannot serve now is refused recoverably;
   only a malformed or out-of-direction frame is terminal. */
static void refuse_locked(const char *code)
{
  cJSON *j=event_locked("protocol_error",0);
  cJSON_AddStringToObject(body(j),"code",code);
  cJSON_AddBoolToObject(body(j),"fatal",0);
  emit_locked(j);
}
static int receive_frame(void *unused,unsigned kind,const unsigned char *bytes,size_t n)
{
  cJSON *j,*p; const char *type,*text,*context; uint64_t seq,r,g,e,id,index;
  int ok=1;
  (void)unused;
  j=kind==1?evg_parse(bytes,n):NULL;
  LOCK();
  if(!j || strcmp(evg_string(j,"session_id"),bridge.session) ||
      !number(j,"sequence",&seq) || seq!=bridge.in_seq+1) ok=0;
  if(ok) {
    bridge.in_seq=seq; type=evg_string(j,"message_type"); p=body(j);
    if(!bridge.negotiated) {
      cJSON *versions=cJSON_GetObjectItemCaseSensitive(p,"versions");
      const char *role=evg_string(p,"role");
      if(strcmp(type,"hello") || !role || strcmp(role,"client") ||
          !cJSON_IsArray(versions) || cJSON_GetArraySize(versions)!=1 ||
          cJSON_GetArrayItem(versions,0)->valuedouble!=1) ok=0;
      else { bridge.negotiated=1; WAKE(); }
    } else if(!strcmp(type,"shutdown")) {
      bridge.shutdown=1; WAKE();
    } else if(!strcmp(type,"cancel_request")) {
      if(!number(j,"request_id",&r) || !number(j,"execution_id",&e) ||
          !number(j,"model_generation",&g) || g!=bridge.generation ||
          r>bridge.request || e>bridge.execution) ok=0;
      else if(bridge.active && r==bridge.request && e==bridge.execution &&
          !bridge.cancel_pending && !bridge.cancelled) {
        bridge.cancel_pending=1; WAKE();
      } /* A late request is inert; it cannot stop a later execution. */
    } else if(!strcmp(type,"submit_input")) {
      cJSON *final=cJSON_GetObjectItemCaseSensitive(p,"final");
      text=evg_string(p,"text"); context=evg_string(p,"input_context");
      if(!bridge.ready || bridge.pending || !number(j,"request_id",&r) || !r ||
          !number(j,"model_generation",&g) || g!=bridge.generation ||
          !number(p,"chunk_index",&index) || index!=bridge.index ||
          index>=EVG_INPUT_CHUNKS || !context || strcmp(context,"main") ||
          !text || strlen(text)>EVG_TEXT_MAX || !cJSON_IsBool(final) ||
          (!cJSON_IsTrue(final) && (!text[0] || index==63)) ||
          bridge.size+strlen(text)>EVG_INPUT_MAX ||
          (!bridge.assembling && r<=bridge.request) ||
          (bridge.assembling && r!=bridge.request)) ok=0;
      else {
        if(!bridge.assembling) bridge.input_deadline=now_ms()+10000;
        bridge.assembling=1; bridge.request=r;
        memcpy(bridge.input+bridge.size,text,strlen(text)+1);
        bridge.size+=strlen(text); bridge.index++;
        if(cJSON_IsTrue(final)) {
          bridge.pending=1; bridge.assembling=0; bridge.index=0;
          bridge.ready=0; WAKE();
        }
      }
    } else if(!strcmp(type,"query_state")) {
      /* Queries use the owner at a ready boundary only. The receiver merely
         records the request; the owner answers it while it is already waiting
         for input, so no interpreter code runs on this thread. */
      if(!number(j,"request_id",&r) || !r || !number(j,"model_generation",&g)) ok=0;
      else if(g!=bridge.generation || r<=bridge.request)
        refuse_locked("query_state_stale_request"); /* never guess a generation */
      else if(bridge.active || !bridge.ready || bridge.context ||
          bridge.pending || bridge.assembling || bridge.query_pending)
        refuse_locked("query_state_not_at_safe_boundary");
      else {
        bridge.request=bridge.query_request=r;
        bridge.query_pending=1; WAKE();
      }
    } else if(!strcmp(type,"prompt_reply")) {
      text=evg_string(p,"text"); context=evg_string(p,"input_context");
      if(!bridge.context || bridge.pending || !text || strlen(text)>EVG_TEXT_MAX ||
          !context || strcmp(context,bridge.context) ||
          !number(j,"request_id",&r) || r!=bridge.request ||
          !number(j,"execution_id",&e) || e!=bridge.execution ||
          !number(j,"model_generation",&g) || g!=bridge.generation ||
          !number(j,"prompt_id",&id) || id!=bridge.prompt) ok=0;
      else {
        strcpy(bridge.input,text); bridge.size=strlen(text);
        bridge.position=0; bridge.pending=1; bridge.context=NULL; WAKE();
      }
    } else ok=0;
  }
  if(!ok) fail_locked();
  UNLOCK(); cJSON_Delete(j); return ok;
}
static THREAD_RESULT receiver(void *unused)
{
  evg_decoder decoder; unsigned char bytes[4096];
  (void)unused; evg_decoder_init(&decoder);
  for(;;) {
    fd_set reads; struct timeval timeout={0,100000}; int k,stop;
    LOCK(); stop=bridge.failed || bridge.shutdown;
    if(bridge.assembling && now_ms()>=bridge.input_deadline) {
      fail_locked(); stop=1;
    }
    UNLOCK(); if(stop) break;
    FD_ZERO(&reads); FD_SET(bridge.socket,&reads);
    k=select((int)bridge.socket+1,&reads,NULL,NULL,&timeout);
    if(k<0 || !evg_tick(&decoder,now_ms())) break;
    if(!k) continue;
    k=recv(bridge.socket,(char *)bytes,sizeof(bytes),0);
    if(k<=0 || !evg_feed(&decoder,bytes,(size_t)k,receive_frame,NULL)) break;
  }
  evg_decoder_free(&decoder);
  LOCK(); if(!bridge.shutdown) fail_locked(); UNLOCK();
  THREAD_RETURN;
}
static int send_bytes(const void *bytes,size_t n)
{
  const char *p=bytes; uint64_t deadline=now_ms()+2000;
  while(n) {
    int k=send(bridge.socket,p,(int)n,0);
    if(k<=0 || now_ms()>deadline) return 0;
    p+=k; n-=k;
  }
  return 1;
}
static THREAD_RESULT writer(void *unused)
{
  (void)unused;
  for(;;) {
    char *s; size_t n; unsigned kind; unsigned char h[EVG_HEADER]; int ok;
    LOCK();
    while(!bridge.count && !bridge.failed && !bridge.closing) WAIT();
    if(bridge.failed || (!bridge.count && bridge.closing)) { UNLOCK(); break; }
    s=bridge.queue[bridge.head]; n=bridge.qlen[bridge.head];
    kind=bridge.qkind[bridge.head]; bridge.head=(bridge.head+1)%128;
    bridge.count--; bridge.queued_bytes-=n;
    WAKE(); /* release a producer waiting for queue room */
    UNLOCK();
    evg_header(h,kind,(uint32_t)n);
    ok=send_bytes(h,sizeof(h)) && send_bytes(s,n); cJSON_free(s);
    if(!ok) { LOCK(); fail_locked(); UNLOCK(); break; }
  }
  THREAD_RETURN;
}
int bridge_open(int *argc,char ***argv)
{
  struct sockaddr_in address; uint64_t deadline; cJSON *j,*p;
#ifdef WIN32
  WSADATA wsa; DWORD timeout=2000;
  int wide_argc,i;
  wchar_t **wide_argv=CommandLineToArgvW(GetCommandLineW(),&wide_argc);
  char **utf8_argv;
  if(!wide_argv) exit(2);
  utf8_argv=calloc((size_t)wide_argc+1,sizeof(char *));
  if(!utf8_argv) exit(2);
  for(i=0;i<wide_argc;i++) {
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide_argv[i],-1,NULL,0,NULL,NULL);
    utf8_argv[i]=malloc((size_t)n);
    if(!n || !utf8_argv[i] || !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,
        wide_argv[i],-1,utf8_argv[i],n,NULL,NULL)) exit(2);
  }
  LocalFree(wide_argv); *argc=wide_argc; *argv=utf8_argv;
  /* Argument storage has process lifetime, like the CRT argv it replaces. */
  InitializeCriticalSection(&mutex); InitializeConditionVariable(&changed);
  if(WSAStartup(MAKEWORD(2,2),&wsa)) exit(2);
#else
  struct timeval timeout={2,0}; signal(SIGPIPE,SIG_IGN);
#endif
  if(*argc<4 || strcmp((*argv)[1],"--bridge") ||
      strlen((*argv)[3])!=32 || strspn((*argv)[3],"0123456789abcdef")!=32) exit(2);
  strcpy(bridge.session,(*argv)[3]);
  bridge.socket=socket(AF_INET,SOCK_STREAM,0);
  memset(&address,0,sizeof(address)); address.sin_family=AF_INET;
  address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  address.sin_port=htons((unsigned short)atoi((*argv)[2]));
  setsockopt(bridge.socket,SOL_SOCKET,SO_SNDTIMEO,(const char *)&timeout,sizeof(timeout));
  if(connect(bridge.socket,(struct sockaddr *)&address,sizeof(address))) exit(2);
  /* Remove only bridge arguments; retain legacy options/datafile order. */
  memmove(*argv+1,*argv+4,(size_t)(*argc-3)*sizeof(char *)); *argc-=3;
#ifdef WIN32
  receiver_handle=CreateThread(NULL,0,receiver,NULL,0,NULL);
  writer_handle=CreateThread(NULL,0,writer,NULL,0,NULL);
  if(!receiver_handle || !writer_handle) exit(2);
#else
  if(pthread_create(&receiver_handle,NULL,receiver,NULL) ||
      pthread_create(&writer_handle,NULL,writer,NULL)) exit(2);
#endif
  deadline=now_ms()+5000;
  for(;;) {
    int done,failed; LOCK(); done=bridge.negotiated; failed=bridge.failed; UNLOCK();
    if(failed || now_ms()>deadline) exit(3);
    if(done) break;
#ifdef WIN32
    Sleep(10);
#else
    { struct timespec delay={0,10000000}; nanosleep(&delay,NULL); }
#endif
  }
  setvbuf(stdout,NULL,_IONBF,0); setvbuf(stderr,NULL,_IONBF,0);
  LOCK(); j=event_locked("capabilities",0); p=body(j);
  cJSON_AddNumberToObject(p,"selected_version",1);
  cJSON_AddStringToObject(p,"role","engine");
  cJSON_AddStringToObject(p,"state","NO_MODEL");
  cJSON_AddStringToObject(p,"build","Surface Evolver 2.30c real bridge");
  { /* Features are the options actually compiled into this engine. */
    cJSON *features=cJSON_CreateArray();
    static const char *always[]={"state_snapshot","query_state","cancel_request",
        "prompt_reply","real_engine"};
    unsigned k;
    for(k=0;k<sizeof(always)/sizeof(always[0]);k++)
      cJSON_AddItemToArray(features,cJSON_CreateString(always[k]));
#if defined(PTHREADS) || defined(WINTHREADS)
    cJSON_AddItemToArray(features,cJSON_CreateString("threads"));
#endif
#ifdef METIS
    cJSON_AddItemToArray(features,cJSON_CreateString("metis"));
#endif
#ifdef LONGDOUBLE
    cJSON_AddItemToArray(features,cJSON_CreateString("long_double"));
#endif
#ifdef LONG_ID
    cJSON_AddItemToArray(features,cJSON_CreateString("long_id"));
#endif
#ifdef EVOLVER_HEADLESS
    cJSON_AddItemToArray(features,cJSON_CreateString("headless"));
#endif
    cJSON_AddItemToObject(p,"features",features);
  }
  emit_locked(j); start_locked(); UNLOCK(); return 1;
}
void bridge_boundary(const char *boundary)
{
  cJSON *j;
  LOCK();
  /* Called only by the outer stdin command loop or startup filename boundary.
     File READ/include and recursive interpreter loops cannot finish execution. */
  if(!strcmp(boundary,"READY_MAIN") && bridge.pending &&
      !bridge.error && !bridge.cancelled) {
    UNLOCK(); return; /* more source lines in the same validated submission */
  }
  bridge.boundary=boundary; bridge.context=NULL;
  bridge.size=bridge.position=0; bridge.pending=bridge.assembling=0; bridge.index=0;
  if(bridge.active) {
    bridge.revision++;
    j=event_locked("state_invalidated",0);
    evg_add_uint(j,"model_generation",bridge.generation);
    evg_add_uint(j,"state_revision",bridge.revision);
    cJSON_AddStringToObject(body(j),"reason","execution_boundary"); emit_locked(j);
    /* Publish the authoritative state before declaring completion, so the
       boundary the GUI sees is already reconciled. A failed command is not
       rolled back; its counts and values are still coherent here. */
    if(!strcmp(boundary,"READY_MAIN") || !strcmp(boundary,"NO_MODEL"))
      snapshot_locked(boundary,0);
    /* Geometry captured during this execution is published beside the state
       it belongs to.  An execution that failed or was cancelled may have
       stopped mid-way through changing the surface, so its capture is
       dropped rather than published against the boundary state. */
    if(bridge.error || bridge.cancelled) geom_snapshot_discard();
    else publish_geometry_locked();
    j=event_locked("command_finished",1);
    evg_add_uint(j,"state_revision",bridge.revision);
    cJSON_AddStringToObject(body(j),"outcome",bridge.cancelled?"cancelled":
        bridge.error?"error":"ok");
    cJSON_AddStringToObject(body(j),"boundary",boundary); emit_locked(j);
    bridge.active=0; bridge.cancel_pending=bridge.cancelled=0;
  }
  bridge.ready=!strcmp(boundary,"READY_MAIN");
  UNLOCK();
}
void bridge_model_reset(void)
{
  cJSON *j; LOCK();
  /* main's empty initialization is not a model replacement. Generation stays
     zero until startup first resets storage for a datafile. */
  if(!bridge.model_initialized) {
    bridge.model_initialized=1; UNLOCK(); return;
  }
  bridge.generation++; bridge.revision=0; bridge.geometry=0;
  geom_snapshot_discard(); /* old-generation geometry can never be published */
  j=event_locked("state_invalidated",0);
  evg_add_uint(j,"model_generation",bridge.generation);
  evg_add_uint(j,"state_revision",0);
  cJSON_AddStringToObject(body(j),"reason","model_replaced"); emit_locked(j); UNLOCK();
}
void bridge_error(int code,const char *text,int mode)
{
  cJSON *j; char number_text[32];
  LOCK(); if(mode!=WARNING) bridge.error=1;
  j=event_locked("diagnostic",1); snprintf(number_text,sizeof(number_text),"%d",code);
  cJSON_AddStringToObject(body(j),"severity",mode==WARNING?"warning":"error");
  cJSON_AddStringToObject(body(j),"code",number_text);
  /* Legacy message buffers are bounded well below one control frame. */
  cJSON_AddStringToObject(body(j),"text",text); emit_locked(j); UNLOCK();
}
/* Called only by the interpreter owner between complete iterations. The
   receiver only writes the mailbox; no C state or recovery path crosses it. */
int bridge_cancel_point(void)
{
  int observed=0; cJSON *j;
  LOCK();
  if(bridge.active && bridge.cancel_pending) {
    bridge.cancel_pending=0; bridge.cancelled=observed=1;
    j=event_locked("cancel_ack",1);
    cJSON_AddStringToObject(body(j),"status","observed"); emit_locked(j);
  }
  UNLOCK();
  return observed;
}
int bridge_input(char *result,int max,const char *context,const char *prompt_text)
{
  int stop; size_t n=0;
  LOCK();
  if(!bridge.pending && !bridge.ready) {
    cJSON *j=event_locked("input_needed",1);
    bridge.context=context; bridge.prompt++;
    evg_add_uint(j,"prompt_id",bridge.prompt);
    cJSON_AddStringToObject(body(j),"state",!strcmp(context,"file_name")?"NO_MODEL":
        !strcmp(context,"graphics")?"READY_GRAPHICS":
        !strcmp(context,"continuation")?"WAITING_CONTINUATION":"WAITING_PROMPT");
    cJSON_AddStringToObject(body(j),"input_context",context);
    cJSON_AddStringToObject(body(j),"text",prompt_text);
    emit_locked(j);
  }
  for(;;) {
    while(!bridge.pending && !bridge.cancel_pending && !bridge.query_pending &&
        !bridge.failed && !bridge.shutdown) WAIT();
    if(bridge.failed || bridge.shutdown || bridge.cancel_pending ||
        !bridge.query_pending) break;
    /* The owner is idle at its declared boundary: answering here cannot
       perturb an execution, and the reply carries the query request ID. */
    bridge.query_pending=0;
    snapshot_locked(bridge.boundary?bridge.boundary:"READY_MAIN",
        bridge.query_request);
    bridge.query_request=0;
  }
  stop=bridge.failed || bridge.shutdown;
  if(stop) {
    int code=bridge.failed?3:0;
    UNLOCK(); my_exit(code); return EOF;
  }
  if(bridge.cancel_pending) {
    UNLOCK();
    bridge_cancel_point();
    kb_error(4901,"Command stopped by user.\n",RECOVERABLE_ABORT);
    return EOF;
  }
  if(!bridge.active) start_locked();
  /* Preserve the lexer MOREIN route. Reserve both marker and terminating NUL.
     The next getstring consumes remaining bytes of this same submission. */
  while(bridge.position<bridge.size && n<(size_t)max-2) {
    char c=bridge.input[bridge.position++];
    if(c=='\r') {
      if(bridge.position<bridge.size && bridge.input[bridge.position]=='\n') bridge.position++;
      break;
    }
    if(c=='\n') break;
    result[n++]=c;
  }
  if(bridge.position<bridge.size && n==(size_t)max-2) result[n++]=MOREIN;
  result[n]=0;
  if(bridge.position==bridge.size) {
    bridge.pending=0; bridge.size=bridge.position=0;
  }
  UNLOCK(); return 1;
}
void bridge_close(int code)
{
  unsigned i;
  if(!code) bridge_boundary("STOPPED");
  LOCK();
  if(bridge.shutdown && !bridge.failed && !code) emit_locked(event_locked("shutdown_ack",0));
  bridge.shutdown=bridge.closing=1; WAKE(); UNLOCK();
#ifdef WIN32
  WaitForSingleObject(writer_handle,3000);
#else
  pthread_join(writer_handle,NULL);
#endif
  shutdown(bridge.socket,2);
#ifdef WIN32
  WaitForSingleObject(receiver_handle,3000);
  CloseHandle(receiver_handle); CloseHandle(writer_handle);
#else
  pthread_join(receiver_handle,NULL);
#endif
  CLOSESOCKET(bridge.socket);
  for(i=0;i<bridge.count;i++) cJSON_free(bridge.queue[(bridge.head+i)%128]);
}

#ifdef WIN32
/* Only the isolated engine uses UTF-8 filenames. Legacy CLI codepage behavior
   and parser/source bytes are unchanged. Keep allocation/recovery local to C. */
FILE *bridge_fopen(const char *name,const char *mode)
{
  wchar_t *wide_name,*wide_mode;
  FILE *file=NULL;
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,NULL,0);
  int m=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,mode,-1,NULL,0);
  if(!n || !m) return NULL;
  wide_name=malloc((size_t)n*sizeof(wchar_t));
  wide_mode=malloc((size_t)m*sizeof(wchar_t));
  if(wide_name && wide_mode &&
      MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide_name,n) &&
      MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,mode,-1,wide_mode,m))
    file=_wfopen(wide_name,wide_mode);
  free(wide_name); free(wide_mode); return file;
}
#endif

#ifdef WIN32
intptr_t bridge_findfirst(const char *name,struct bridge_finddata *data)
{
  wchar_t *wide_name;
  struct _wfinddata_t wide_data;
  intptr_t result=-1;
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,NULL,0);
  if(!n) return -1;
  wide_name=malloc((size_t)n*sizeof(wchar_t));
  if(!wide_name) return -1;
  if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide_name,n))
    result=_wfindfirst(wide_name,&wide_data);
  if(result!=-1 && !WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide_data.name,
      -1,data->name,sizeof(data->name),NULL,NULL)) {
    _findclose(result); result=-1;
  }
  free(wide_name); return result;
}
#endif
