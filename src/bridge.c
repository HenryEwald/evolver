/* Interpreter owner adapter. Receiver/writer touch transport bookkeeping only.
   No recovery jump, parser call, or web access occurs on a transport thread. */
#ifdef WIN32
#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>
#include <shellapi.h>
#include <direct.h>
#endif
#include "include.h"
#include "../gui/protocol/protocol.h"
#include "geomsnap.h"
#include "constraintvis.h"
#include <float.h>
#ifndef WIN32
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <netinet/tcp.h>
#include <unistd.h>
#endif

/* Element pages (phase 12).  A query may ask for one bounded page of one
   element type, or for a bounded list of packed element IDs.  Both answers
   ride the existing state_snapshot as an optional additive v1 field, so no
   message type, required field or limit changed. */
#define BRIDGE_QUERY_IDS 64
#define BRIDGE_PAGE_MAX 200
/* Live geometry (D-204): the shortest gap between two provisional frames of
   one execution.  The first frame also waits this long after the execution
   starts, so a quick command still publishes only its final boundary frame. */
#define BRIDGE_LIVE_MS 200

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
  uint64_t live_ms;   /* execution start or last provisional frame (D-204) */
  uint64_t live_cost; /* ms the last provisional frame took to send and drain */
  int live_sent;      /* the current capture already went out provisionally */
  int negotiated,failed,shutdown,closing,active,error,ready,pending,assembling,model_initialized;
  int cancel_pending,cancelled;
  int query_pending;
  int query_numerical;
  uint64_t query_request;
  /* Element page requested by the query being answered (phase 12).  -1 means
     the query asked for state only, which is every pre-phase-12 client. */
  int query_region; /* D-301: planes the query staged, or -1 for none */
  double query_planes[GEOM_REGION_PLANES][4];
  int query_element_type;
  unsigned query_offset,query_limit,query_id_count;
  element_id query_ids[BRIDGE_QUERY_IDS];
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

/* Run progress (D-259).  evaltree.c reports each counted repeat ("g 500",
   "{ g 10; r } 5") as it begins, completes a pass and ends; the key is the
   address of the loop's done counter on the evaluation stack.  The nest is
   bookkeeping only: it is read on the interpreter owner when a provisional
   frame goes out and never changes what the interpreter does.  A loop left
   by an error or a break never reports its end, so a loop that begins at or
   below a recorded key drops that stale entry first. */
#define BRIDGE_REPEAT_DEPTH 8
static struct { const void *key; long done,count; } repeat_nest[BRIDGE_REPEAT_DEPTH];
static int repeat_depth,repeat_overflow;
static long repeat_loops;
void bridge_repeat(int op,const void *key,long n)
{
  int i;
  if(op==0) {
    while(repeat_depth>0 && (const char *)repeat_nest[repeat_depth-1].key>=(const char *)key)
      repeat_depth--;
    if(repeat_depth==0) { repeat_loops++; repeat_overflow=0; }
    if(repeat_depth>=BRIDGE_REPEAT_DEPTH) { repeat_overflow++; return; }
    repeat_nest[repeat_depth].key=key;
    repeat_nest[repeat_depth].done=0;
    repeat_nest[repeat_depth].count=n;
    repeat_depth++;
    return;
  }
  for(i=repeat_depth-1;i>=0;i--) if(repeat_nest[i].key==key) break;
  if(i<0) return;
  if(op==1) { repeat_nest[i].done=n; repeat_depth=i+1; }
  else repeat_depth=i;
}
static void repeat_reset(void) { repeat_depth=0; repeat_overflow=0; repeat_loops=0; }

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
  bridge.live_ms=now_ms(); bridge.live_cost=0;
  repeat_reset();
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
/* Count the same values and object keys as protocol.c's strict preflight.
   The fixed snapshot fields have grown since the original list allowance;
   they and a requested first element must fit before optional lists do. */
static long bridge_json_tokens(const cJSON *j)
{
  const cJSON *child;
  long count=1;
  for(child=j->child;child;child=child->next)
    count+=bridge_json_tokens(child)+(cJSON_IsObject(j)?1:0);
  return count;
}
static long bridge_json_bytes(const cJSON *j)
{
  char *text=cJSON_PrintUnformatted(j);
  long count=text?(long)strlen(text):(long)EVG_CONTROL_MAX;
  cJSON_free(text);
  return count;
}
/* Keep a finished entry only if its measured size fits. An estimate per kind
   goes stale when a field is added, and the frame is then refused. */
static int bridge_add_entry(cJSON *list,cJSON *entry,
                            struct bridge_budget *budget)
{
  if(bridge_spend(budget,bridge_json_tokens(entry),
                  bridge_json_bytes(entry)+1)) {
    cJSON_AddItemToArray(list,entry); return 1;
  }
  cJSON_Delete(entry);
  return 0;
}
static void bridge_snapshot_budget(const cJSON *j,
                                  struct bridge_budget *budget,long reserve)
{
  long tokens=2048-bridge_json_tokens(j)-reserve;
  long bytes=(long)EVG_CONTROL_MAX-bridge_json_bytes(j)-512;
  budget->tokens=tokens>0?tokens:0;
  budget->bytes=bytes>0?bytes:0;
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
/* content_rank has only digits in protocol v1 and stays 0 for a negative rank,
   which content_rank_signed then gives as declared. */
static void add_content_rank(cJSON *o,int rank)
{
  char text[32];
  add_count(o,"content_rank",(long)rank);
  if(rank>=0) return;
  snprintf(text,sizeof(text),"%d",rank);
  cJSON_AddStringToObject(o,"content_rank_signed",text);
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
/* D-304: one rule for every published body volume, quantity and method
   instance.  A value is current only if a pass computed it after the last
   change that can affect it: value_current() in query.c.  A snapshot only
   reports this: it never triggers calc_content(). */
static int bridge_volumes_current(void)
{
  body_id b_id;
  if(!web.bodycount) return 1;
  FOR_ALL_BODIES(b_id)
    if(!equal_id(b_id,web.outside_body) && !body_volume_current(b_id))
      return 0;
  return 1;
}
static int bridge_values_stale(void)
{
  int k;
  if(!bridge_volumes_current()) return 1;
  for(k=0;k<gen_quant_count;k++) {
    struct gen_quant *q=GEN_QUANT(k);
    if(q->flags & Q_DELETED) continue;
    if(!(q->flags & (Q_FIXED|Q_INFO|Q_ENERGY))) continue;
    if(!value_current(q->timestamp)) return 1;
  }
  return 0;
}
/* Declared constraints and parametric boundaries actually in use (phase 15);
   defined with the rest of the declaration lists below. */
static long bridge_constraint_count(void);
static long bridge_boundary_count(void);
/* Capability enablement. Build features come from the options actually
   compiled in; model features come from web, each with the source guard that
   makes the operation unavailable. Never a hard-coded list. */
/* 21ag: owner-thread result of the existing CRT call. CLI behavior is unchanged.
   On POSIX this is the raw wait status; on Windows it is the process status. */
static int system_result_known,system_result;
static int bridge_sandbox_on;
int bridge_sandboxed(void) { return bridge_sandbox_on; }
/* --data-only: a datafile contributes its surface only. startup() closes the
   file before its read section runs, and load_library is refused. */
static int bridge_data_only_on;
int bridge_data_only(void) { return bridge_data_only_on; }
void bridge_system(const char *command_line)
{
  char result[100];
  if(bridge_sandboxed())
    kb_error(5901,"External processes are disabled in this engine (--sandbox).",RECOVERABLE);
  system_result=system(command_line);
  system_result_known=1;
  sprintf(result,"External process status: %d\n",system_result);
  outstring(result);
}

/* UI sweep (D-257): reorder_storage (storage.c) sorts every element type that
   has elements by its *_order_key extra attribute and refuses with ERROR 2188
   when one is missing.  The same names and the same case-insensitive match
   are tested here; only the extra-attribute table is read. */
static void add_reorder_storage_capability(cJSON *caps,int loaded)
{
  static const char *keys[NUMELEMENTS]={"vertex_order_key","edge_order_key",
    "facet_order_key","body_order_key","facetedge_order_key"};
  char reason[200];
  int i,k,ok=loaded;
  reason[0]=0;
  if(!loaded) strcpy(reason,"No model is loaded.");
  for(i=0;ok && i<NUMELEMENTS;i++) {
    struct extra *ex;
    int found=0;
    if(web.skel[i].count==0) continue;
    for(k=0,ex=EXTRAS(i);k<web.skel[i].extra_count;k++,ex++)
      if(stricmp((char*)keys[i],ex->name)==0) { found=1; break; }
    if(!found) {
      ok=0;
      sprintf(reason,"reorder_storage needs a %s extra attribute holding the "
        "sort key (storage.c, ERROR 2188); define it in the datafile or with "
        "define %s attribute %s real.",keys[i],
        i==VERTEX?"vertex":i==EDGE?"edge":i==FACET?"facet":i==BODY?"body":
        "facetedge",keys[i]);
    }
  }
  cJSON_AddBoolToObject(caps,"reorder_storage",ok?1:0);
  if(!ok) cJSON_AddStringToObject(caps,"reorder_storage_reason",reason);
}

/* 21at: second-order flows and build-only solver flags.  sobolev() and
   dirichlet() (hessian2.c) refuse fixed constraints with 2082/2081, but they
   test fixed_constraint_flag, which fixvol.c only sets while iterating; the
   same body and quantity test is therefore made here directly.  Nothing is
   evaluated or recalculated. */
static void add_metric_flow_capabilities(cJSON *caps,int loaded)
{
  int constrained=0,n;
  body_id b_id;
  if(loaded)
  {
    if(!web.pressure_flag && !everything_quantities_flag)
      FOR_ALL_BODIES(b_id)
        if(get_battr(b_id) & (FIXEDVOL|PRESSURE)) constrained=1;
    for(n=0;n<gen_quant_count;n++)
    {
      struct gen_quant *q=GEN_QUANT(n);
      if(!(q->flags & Q_DELETED) && (q->flags & (Q_FIXED|Q_CONSERVED)))
        constrained=1;
    }
  }
  /* sobolev() itself tests the possibly stale flag: after a load it keeps
     the previous model's value until an iteration recomputes it. */
  cJSON_AddBoolToObject(caps,"sobolev_flow",loaded && !constrained &&
      !fixed_constraint_flag &&
      web.representation==SOAPFILM && web.modeltype==LINEAR);
  cJSON_AddStringToObject(caps,"sobolev_flow_reason",
    "sobolev and sobolev_seek work only on area in a linear soap film with a "
    "fixed boundary: no volume, pressure or fixed-quantity constraints "
    "(hessian2.c, error 2082; commands.htm#sobolev). After loading a model "
    "the engine keeps the previous constraint flag until an iteration (g) "
    "recomputes it.");
  cJSON_AddBoolToObject(caps,"dirichlet_flow",0);
  cJSON_AddStringToObject(caps,"dirichlet_flow_reason",
    "Unavailable in this engine: dirichlet() in hessian2.c clears its "
    "assembled linear system before factoring it, so dirichlet and "
    "dirichlet_seek fail with 1839/1837 (empty linear system) under minimal "
    "degree factoring and are unsafe under YSMP.");
  /* iterate.c: with a metric, metric_convert_flag runs FOR_ALL_VERTICES
     inside the vertex loop that uses the same v_id, so g never returns;
     without a metric the flag is not read.  Switching it off stays open. */
  cJSON_AddBoolToObject(caps,"metric_conversion",loaded && metric_convert_flag);
  cJSON_AddStringToObject(caps,"metric_conversion_reason",
    "Unavailable in this engine: with a Riemannian metric defined, metric "
    "conversion makes g loop forever (iterate.c reuses the vertex loop "
    "variable in a nested FOR_ALL_VERTICES); without a metric it has no "
    "effect. Only switching it off is offered.");
#ifdef BLAS
  cJSON_AddBoolToObject(caps,"blas",loaded?1:0);
#else
  cJSON_AddBoolToObject(caps,"blas",0);
  cJSON_AddStringToObject(caps,"blas_reason",
    "Unavailable: this engine is not compiled with -DBLAS (warning 2472). "
    "In such a build the blas_flag evaluator also continues into the ritz "
    "case (evalmore.c), so it is never sent.");
#endif
}
static void add_capabilities(cJSON *values,int loaded)
{
  cJSON *caps=cJSON_AddObjectToObject(values,"capabilities");
  int simplex=loaded && web.representation==SIMPLEX;
  cJSON_AddBoolToObject(caps,"external_processes",!bridge_sandboxed());
  if(bridge_sandboxed())
    cJSON_AddStringToObject(caps,"external_processes_reason","--sandbox");
  if(bridge_data_only())
  { cJSON_AddBoolToObject(caps,"datafile_commands",0);
    cJSON_AddStringToObject(caps,"datafile_commands_reason","--data-only");
  }
  cJSON_AddBoolToObject(caps,"model_loaded",loaded?1:0);
  cJSON_AddBoolToObject(caps,"constraint_surfaces",loaded && convis_supported());
  cJSON_AddStringToObject(caps,"constraint_surfaces_reason",convis_reason());
  cJSON_AddBoolToObject(caps,"vertex_mean_curvature",loaded && !simplex);
  cJSON_AddBoolToObject(caps,"vertex_force_dump",loaded && (SDIM==2 || SDIM==3));
  cJSON_AddStringToObject(caps,"vertex_force_dump_reason",
    "E prints coordinate and force components only in space dimensions 2 "
    "and 3; its legacy dump_force routine has no component output for other dimensions.");
  cJSON_AddStringToObject(caps,"vertex_mean_curvature_reason",
    "mean_curvature is defined for string and soapfilm vertices; the legacy "
    "routine has no simplex curvature implementation (elements.htm#mean_curvature).");
  cJSON_AddBoolToObject(caps,"close_native_display",0);
  cJSON_AddBoolToObject(caps,"live_geometry",1);
  cJSON_AddBoolToObject(caps,"transform_parity_array",0);
  cJSON_AddStringToObject(caps,"transform_parity_array_reason",
    "view_transform_parity is unavailable in this engine: its lexer keyword "
    "is disabled and no global array replaces it. Reads give syntax error "
    "2381; indexed assignments give 2380.");
  cJSON_AddBoolToObject(caps,"transform_matrix_array",1);
  cJSON_AddBoolToObject(caps,"transform_color_array",loaded &&
    globals(view_transform_swap_colors_global)->attr.arrayptr->datacount>0);
  cJSON_AddStringToObject(caps,"transform_color_array_reason",
    "No allocated view_transform_swap_colors entries in this model. "
    "Declare view transforms or generate them first.");
  cJSON_AddStringToObject(caps,"close_native_display_reason",
    "Unavailable in the isolated engine: close_show/show_off call the null "
    "native-window callback. There is no native graphics window to close; "
    "these commands do not close the integrated snapshot viewport.");
  cJSON_AddBoolToObject(caps,"surface_zoom",loaded &&
    !(web.bodycount && web.representation==SOAPFILM));
  cJSON_AddStringToObject(caps,"surface_zoom_reason",
    "The engine's zoom/Z removes geometry outside a vertex radius; it is "
    "not implemented for soap films with bodies (error 1540).");
  cJSON_AddBoolToObject(caps,"display_colormap",0);
  cJSON_AddStringToObject(caps,"display_colormap_reason",
    "Unavailable in the integrated viewport: colorfile selects a backend "
    "colormap resource; the snapshot carries color indices, not that palette. "
    "The engine retains the filename, but this renderer cannot apply the file.");
  cJSON_AddBoolToObject(caps,"external_shell",0);
  cJSON_AddStringToObject(caps,"external_shell_reason",
    "Unavailable in the isolated engine: shell requires an interactive terminal; "
    "the bridge does not forward terminal input to child processes. Use system "
    "with an explicit command line for a noninteractive command.");
  cJSON_AddBoolToObject(caps,"geomview_transport",0);
#ifndef OOGL
  cJSON_AddStringToObject(caps,"geomview_transport_reason",
    "Unavailable: this engine is not compiled for Geomview (no OOGL; error 2076). "
#ifdef WIN32
    "Native Windows has no Geomview reader. "
#endif
    "OOGL file export remains available.");
#elif defined(WIN32)
  cJSON_AddStringToObject(caps,"geomview_transport_reason",
    "Unavailable: there is no Windows version of Geomview (error 2414); "
    "no Geomview reader is connected. OOGL file export remains available.");
#else
  cJSON_AddStringToObject(caps,"geomview_transport_reason",
    "Unavailable: no Geomview reader endpoint is configured in this isolated "
    "engine session. OOGL file export remains available.");
#endif
  /* 21af / 21aa: the evaluator refuses PERMLOAD with 3364 before loading. */
  cJSON_AddBoolToObject(caps,"permload",0);
  cJSON_AddStringToObject(caps,"permload_reason",
    "Unavailable in this engine: permload raises error 3364 before loading. "
    "Use load to replace the model.");
#ifdef METIS
  cJSON_AddBoolToObject(caps,"metis_partitioning",loaded?1:0);
#else
  cJSON_AddBoolToObject(caps,"metis_partitioning",0);
  /* 21ba: cmake/FindMetis.cmake found no METIS library for this build. */
  cJSON_AddStringToObject(caps,"metis_partitioning_reason",
    "Unavailable: this engine is built without the optional METIS library "
    "(no -DMETIS; cmake/FindMetis.cmake found none). metis, kmetis, ometis, "
    "body_metis, metis_readjust and metis_factor need it.");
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
  /* How this build packs an element ID (storage.h), so a client can name the
     element an ID refers to with the interpreter's own arithmetic instead of
     assuming one.  `ordinal = id & ((1<<offset_bits)-1)` and the user-facing
     index the command language takes is `ordinal+1`, exactly what ELNAME()
     prints; the valid, sign and type bits are the same ones `valid_id`,
     `inverse_id` and `id_type` test.  Phase 17, D-055: additive and inert. */
  add_count(caps,"element_id_offset_bits",(long)TASK_ID_SHIFT);
  add_count(caps,"element_id_sign_bit",(long)SIGNSHIFT);
  add_count(caps,"element_id_valid_bit",(long)VALIDSHIFT);
  add_count(caps,"element_id_type_shift",(long)TYPESHIFT);
  cJSON_AddBoolToObject(caps,"named_quantities",loaded && gen_quant_count>0);
  cJSON_AddBoolToObject(caps,"state_numerical_details",1);
  cJSON_AddBoolToObject(caps,"method_instances",loaded && meth_inst_count>LOW_INST);
  cJSON_AddBoolToObject(caps,"hessian",loaded?1:0);
  add_metric_flow_capabilities(caps,loaded);
  cJSON_AddBoolToObject(caps,"histograms",loaded?1:0);
  cJSON_AddBoolToObject(caps,"diagnostics",loaded?1:0);
  add_reorder_storage_capability(caps,loaded);
  cJSON_AddBoolToObject(caps,"body_volumes",loaded && web.bodycount>0);
  /* Phase 15. A constraint or boundary can only be inspected or assigned when
     the loaded model declares one, and a runtime parameter edit needs a
     declared parameter; each key is the model's own declaration count. */
  cJSON_AddBoolToObject(caps,"constraints",
      loaded && bridge_constraint_count()>0);
  cJSON_AddBoolToObject(caps,"boundaries",
      loaded && bridge_boundary_count()>0);
  cJSON_AddBoolToObject(caps,"parameters",
      loaded && bridge_parameter_count()>0);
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
  /* trirevis.c:57 - the one model refine() refuses outright. */
  cJSON_AddBoolToObject(caps,"refinement",
      loaded && !(web.modeltype==LAGRANGE && web.representation==SIMPLEX));
  /* trirevis.c:2041,2044 - equiangulate() refuses the Lagrange model and the
     string model; the simplex case has its own implementation. */
  cJSON_AddBoolToObject(caps,"equiangulation",
      loaded && web.modeltype!=LAGRANGE && web.dimension!=1);
}
/* Single letters that a datafile or a command has redefined
   (doc/single.htm, "Single letter redefinition").  A redefined letter no
   longer means its built-in command, so a control bound to one must be able
   to say so rather than claim built-in semantics.  This is an optional
   additive v1 field: the array is present whenever a model is loaded and is
   empty when nothing is redefined.  lexinit.c clears the table on every load,
   and dump.c reads the same `start` guard. */
static void add_redefined_letters(cJSON *values,int loaded)
{
  cJSON *list=cJSON_AddArrayToObject(values,"redefined_letters");
  int i;
  if(!loaded) return;
  for(i=0;i<128;i++) {
    char text[2];
    if(!single_redefine[i].start) continue;
    if(!((i>='a'&&i<='z')||(i>='A'&&i<='Z'))) continue;
    text[0]=(char)i; text[1]='\0';
    cJSON_AddItemToArray(list,cJSON_CreateString(text));
  }
}
/* The engine's own current directory (card 21ae, D-103): where a relative
   name in `read`, `load`, `dump` and the other file commands resolves before
   EVOLVERPATH is searched, and what `chdir` changes.  No command prints it
   (`whereami` is a breakpoint stack trace), so it is published here.  This
   is an optional additive v1 field, present with or without a model; on
   Windows it is UTF-8, like every other engine path under the bridge.  It is
   absent only when the directory cannot be read. */
static void add_working_directory(cJSON *values)
{
#ifdef WIN32
  wchar_t *wide=_wgetcwd(NULL,0);
  char *text=NULL;
  int n;
  if(!wide) return;
  n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,NULL,0,NULL,NULL);
  if(n>0 && (text=malloc((size_t)n))!=NULL &&
      WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,-1,text,n,NULL,NULL))
    cJSON_AddStringToObject(values,"working_directory",text);
  free(text); free(wide);
#else
  char *text=getcwd(NULL,0);
  if(text) cJSON_AddStringToObject(values,"working_directory",text);
  free(text);
#endif
}
/* First-order solver settings, plus the motion total iterate() accumulates
   (phase 13).  Every field is read straight from the globals iterate.c itself
   uses, and nothing is computed or refreshed here, so a snapshot still
   perturbs no number (D-008, D-025).  This is an optional additive v1 field,
   present whenever a model is loaded; its absence means unknown, never a
   default.  Second-order and Hessian settings are deliberately absent:
   phase 13 is first-order evolution only. */
static void add_solver(cJSON *values,int loaded)
{
  cJSON *s;
  if(!loaded) return;
  s=cJSON_AddObjectToObject(values,"solver");
  /* web.motion_flag is set for a fixed scale of motion and clear while
     iterate() seeks the minimum energy along the gradient (web.h line 59). */
  cJSON_AddStringToObject(s,"scale_mode",web.motion_flag?"fixed":"optimizing");
  add_real(s,"scale",web.scale);
  /* The upper bound iterate() clamps an optimized scale to. */
  add_real(s,"scale_limit",web.maxscale);
  /* iterate.c: move_vertices(ACTUAL_MOVE,web.scale_scale*web.scale). */
  add_real(s,"scale_scale",web.scale_scale);
  cJSON_AddBoolToObject(s,"conjugate_gradient",conj_grad_flag?1:0);
  cJSON_AddBoolToObject(s,"ribiere",ribiere_flag?1:0);
  cJSON_AddBoolToObject(s,"check_increase",check_increase_flag?1:0);
  cJSON_AddBoolToObject(s,"jiggle",web.jiggle_flag?1:0);
  add_real(s,"jiggle_temperature",web.temperature);
  /* The remaining first-order motion settings iterate() itself branches on.
     Nothing second-order appears here. */
  cJSON_AddBoolToObject(s,"area_normalization",web.area_norm_flag?1:0);
  cJSON_AddBoolToObject(s,"runge_kutta",runge_kutta_flag?1:0);
  cJSON_AddBoolToObject(s,"diffusion",web.diffusion_flag?1:0);
  add_real(s,"diffusion_coefficient",web.diffusion_const);
  cJSON_AddBoolToObject(s,"homothety",web.homothety?1:0);
  /* iterate.c: total_time += web.scale after each accepted move. */
  add_real(s,"total_time",total_time);
}
/* 21ak: topology settings read at the owner boundary. No recalc or poll. */
static void add_topology_settings(cJSON *values,int loaded)
{
  cJSON *s;
  if(!loaded) return;
  s=cJSON_AddObjectToObject(values,"topology_settings");
  cJSON_AddBoolToObject(s,"autopop",autopop_flag?1:0);
  cJSON_AddBoolToObject(s,"autopop_quartic",autopop_quartic_flag?1:0);
  cJSON_AddBoolToObject(s,"autochop",autochop_flag?1:0);
  add_real(s,"autochop_length",autochop_length);
  cJSON_AddBoolToObject(s,"immediate_autopop",immediate_autopop_flag?1:0);
  cJSON_AddBoolToObject(s,"star_finagling",star_finagling?1:0);
  cJSON_AddBoolToObject(s,"force_deletion",force_deletion?1:0);
  cJSON_AddBoolToObject(s,"pop_disjoin",pop_disjoin_flag?1:0);
  cJSON_AddBoolToObject(s,"pop_enjoin",pop_enjoin_flag?1:0);
  cJSON_AddBoolToObject(s,"pop_to_edge",pop_to_edge_flag?1:0);
  cJSON_AddBoolToObject(s,"pop_to_face",pop_to_face_flag?1:0);
  cJSON_AddBoolToObject(s,"kraynikpopvertex",kraynikpopvertex_flag?1:0);
  cJSON_AddBoolToObject(s,"kraynikpopedge",kraynikpopedge_flag?1:0);
}
/* 21as: inert legacy curvature state and applicability. Declaration indexes
   must belong to this model; stale globals after load are not capabilities. */
static void add_curvature_settings(cJSON *values,int loaded)
{
  cJSON *s,*caps;
  int film,square,mean,gauss,i,k,j,named_boundary=0;
  const char *names[]={"boundary_curvature","normal_curvature","mean_curvature_integral","sqgauss","conf_edge","div_normal_curvature","kusner","effective_area"};
  int flags[]={boundary_curvature_flag,normal_curvature_flag,mean_curv_int_flag,sqgauss_flag,conf_edge_curv_flag,div_normal_curvature_flag,kusner_flag,effective_area_flag};
  int applies[8];
  if(!loaded) return;
  caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  film=web.representation==SOAPFILM && web.modeltype==LINEAR && SDIM==3
       && !quantities_only_flag;
  square=film && square_curvature_flag;
  mean=film && lookup_global("mean_curvature_modulus")==mean_curvature_param
       && lookup_global("mean_curvature_modulus")>=0;
  gauss=film && lookup_global("square_gauss_modulus")==sqgauss_param
       && lookup_global("square_gauss_modulus")>=0;
  /* These named methods also consult boundary_curvature_flag. Other
     curvature formula toggles do not choose a named method. */
  if(web.representation==SOAPFILM && web.modeltype==LINEAR)
    for(k=0;k<gen_quant_count;k++)
    {
      struct gen_quant *q=GEN_QUANT(k);
      if(!(q->flags & Q_ENERGY) || (q->flags & Q_DELETED)) continue;
      for(j=0;j<q->method_count;j++)
      {
        struct method_instance *mi=METH_INSTANCE(abs(q->meth_inst[j]));
        const char *name=basic_gen_methods[mi->gen_method].name;
        if(!strcmp(name,"sq_mean_curvature") ||
           !strcmp(name,"normal_sq_mean_curvature") ||
           !strcmp(name,"eff_area_sq_mean_curvature") ||
           !strcmp(name,"mix_sq_mean_curvature")) named_boundary=1;
      }
    }
  applies[0]=square || mean || named_boundary; applies[1]=square;
  applies[2]=mean; applies[3]=gauss; applies[4]=square;
  applies[5]=square; applies[6]=square; applies[7]=square;
  s=cJSON_AddObjectToObject(values,"curvature_settings");
  for(i=0;i<8;i++)
  {
    char key[100];
    cJSON_AddBoolToObject(s,names[i],flags[i]?1:0);
    sprintf(key,"curvature_%s",names[i]);
    cJSON_AddBoolToObject(caps,key,applies[i] && i!=5);
    strcat(key,"_reason");
    cJSON_AddStringToObject(caps,key,i==5 ?
      "div_normal_curvature has no force implementation (errors 1646/1761); g cannot evolve this energy." :
      i==0 ? "Requires a linear soapfilm curvature energy using vertex-star areas (legacy or sq_mean_curvature family methods)." :
      "Requires the corresponding legacy curvature declaration in a linear 3D soapfilm, outside quantities_only mode. Named quantities use their method settings instead.");
    sprintf(key,"%s_applicable",names[i]);
    cJSON_AddBoolToObject(s,key,applies[i]);
  }
}
/* 21au: evolution flow model switches, read from the globals iterate.c,
   calcforc.c and method2.c branch on.  Coefficients that are user globals
   are published only when the model defines them.  Nothing is evaluated. */
static void add_flow_settings(cJSON *values,int loaded)
{
  cJSON *s,*caps;
  int g,film,bodies;
  if(!loaded) return;
  caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  film=web.representation==SOAPFILM;
  bodies=web.skel[BODY].count>0;
  s=cJSON_AddObjectToObject(values,"flow_settings");
  cJSON_AddBoolToObject(s,"sobolev_mode",sobolev_flag?1:0);
  cJSON_AddBoolToObject(s,"dirichlet_mode",dirichlet_flag?1:0);
  cJSON_AddBoolToObject(s,"deturck",unit_normal_flag?1:0);
  add_real(s,"deturck_factor",deturck_factor);
  cJSON_AddBoolToObject(s,"zener_drag",zener_drag_flag?1:0);
  if((g=lookup_global(ZENER_COEFF_NAME))>=0)
    add_real(s,"zener_coeff",globals(g)->value.real);
  cJSON_AddBoolToObject(s,"pinning",check_pinning_flag?1:0);
  cJSON_AddBoolToObject(s,"self_similar",self_similar_flag?1:0);
  if((g=lookup_global(SELFSIM_NAME))>=0)
    add_real(s,"self_sim_coeff",globals(g)->value.real);
  cJSON_AddBoolToObject(s,"ambient_pressure",web.pressure_flag?1:0);
  add_real(s,"ambient_pressure_value",web.pressure);
  cJSON_AddBoolToObject(s,"volgrads_every",volgrads_every_flag?1:0);
  cJSON_AddBoolToObject(s,"homothety",web.homothety?1:0);
  add_real(s,"homothety_target",homothety_target);
  /* evalmore.c SOBOLEV_MODE_ flips dirichlet_flag and then clears it. */
  cJSON_AddBoolToObject(caps,"flow_sobolev_mode",0);
  cJSON_AddStringToObject(caps,"flow_sobolev_mode_reason",
    "Unavailable in this engine: sobolev_mode flips the Dirichlet flag and "
    "then clears it (evalmore.c), so sobolev_flag never changes; the command "
    "only converts the model to named quantities.");
  cJSON_AddBoolToObject(caps,"flow_dirichlet_mode",film && web.modeltype==LINEAR);
  cJSON_AddStringToObject(caps,"flow_dirichlet_mode_reason",
    "dirichlet_mode changes the facet area Hessian of a linear soap film "
    "(method2.c, error 2144); switching it on converts the model to named quantities.");
  cJSON_AddBoolToObject(caps,"flow_deturck",film);
  cJSON_AddStringToObject(caps,"flow_deturck_reason",
    "DeTurck unit normal motion adds facet vertex normals to the force "
    "(calcforc.c); soap film models only.");
  cJSON_AddBoolToObject(caps,"flow_zener_drag",1);
  cJSON_AddBoolToObject(caps,"flow_pinning",1);
  cJSON_AddBoolToObject(caps,"flow_self_similar",1);
  cJSON_AddBoolToObject(caps,"flow_volgrads_every",1);
  cJSON_AddBoolToObject(caps,"flow_ambient_pressure",bodies);
  cJSON_AddStringToObject(caps,"flow_ambient_pressure_reason",
    "Ambient pressure replaces body volume constraints; this model has no bodies.");
  cJSON_AddBoolToObject(caps,"flow_homothety",bodies);
  cJSON_AddStringToObject(caps,"flow_homothety_reason",
    "Cannot do homothety without bodies (error 1233).");
}
/* 21av: numeric iteration switches.  Only switching approx_curv off is
   offered; typed on, it works (FIX-471).  stability_test crashes on models
   with fixed or boundary vertices and is never sent. */
static void add_numeric_settings(cJSON *values,int loaded)
{
  cJSON *s,*caps;
  if(!loaded) return;
  caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  s=cJSON_AddObjectToObject(values,"numeric_settings");
  cJSON_AddBoolToObject(s,"estimate",estimate_flag?1:0);
  cJSON_AddBoolToObject(s,"post_project",post_project_flag?1:0);
  cJSON_AddBoolToObject(s,"normal_motion",normal_motion_flag?1:0);
  cJSON_AddBoolToObject(s,"old_area",old_area_flag?1:0);
  cJSON_AddBoolToObject(s,"approx_curv",approx_curve_flag?1:0);
  cJSON_AddBoolToObject(caps,"numeric_approx_curv",approx_curve_flag?1:0);
  cJSON_AddStringToObject(caps,"numeric_approx_curv_reason",
    "approx_curv is off. Only switching it off is offered here; type "
    "approx_curv on at the command prompt to use it.");
  cJSON_AddBoolToObject(caps,"stability_test",0);
  cJSON_AddStringToObject(caps,"stability_test_reason",
    "Unavailable in this engine: stability_test crashes or corrupts memory on "
    "models with fixed or boundary vertices (mobility_setup; measured on cat, "
    "quad, mound and cube with a fixed vertex).");
  cJSON_AddBoolToObject(caps,"utest",web.representation==SIMPLEX);
  cJSON_AddStringToObject(caps,"utest_reason",
    "utest tests whether a simplex triangulation is Delaunay; simplex model only (misc.htm#utest).");
}
/* 21aw: console output switches, read from the globals outstring(), go
   and the loader test.  warning_messages itself is read only by an explicit
   print; its new-message count is published. */
static void add_output_settings(cJSON *values,int loaded)
{
  cJSON *s;
  if(!loaded) return;
  s=cJSON_AddObjectToObject(values,"output_settings");
  cJSON_AddBoolToObject(s,"quiet",quiet_flag?1:0);
  cJSON_AddBoolToObject(s,"quietgo",quiet_go_flag?1:0);
  cJSON_AddBoolToObject(s,"verbose",verbose_flag?1:0);
  cJSON_AddBoolToObject(s,"quietload",quiet_load_flag?1:0);
  cJSON_AddBoolToObject(s,"break_after_warning",break_after_warning?1:0);
  cJSON_AddBoolToObject(s,"show_all_quantities",show_all_quantities?1:0);
  add_count(s,"warning_messages_new",(long)warning_messages_new);
}
/* 21ax: the breakpoints evaltree.c records (its breaklist/breakcount; the
   same layout is declared here, since evaltree.c keeps no header), and the
   capability of whereami. The 2.70a evaluator handles null trace entries
   and return nodes while printing the current breakpoint stack. */
struct bridge_breakinfo { int name_id; int line; };
extern struct bridge_breakinfo breaklist[];
extern int breakcount;
static void add_breakpoints(cJSON *values,int loaded)
{
  cJSON *list,*caps;
  int i;
  if(!loaded) return;
  caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  list=cJSON_AddArrayToObject(values,"breakpoints");
  for(i=0;i<breakcount;i++)
  {
    cJSON *b=cJSON_CreateObject();
    struct expnode *proc=&(globals(breaklist[i].name_id)->value.proc);
    struct treenode *n;
    int live=0;
    /* Redefining the procedure (reading its file again) replaces its nodes;
       the engine's list keeps the entry, but no node carries the flag. */
    if((globals(breaklist[i].name_id)->flags & (SUBROUTINE|FUNCTION_NAME|PROCEDURE_NAME)) &&
       proc->start && proc->root)
      for(n=proc->start;n!=proc->root;n++)
        if(n->line_no==breaklist[i].line && (n->flags & BREAKPOINT_NODE)) live=1;
    cJSON_AddStringToObject(b,"procedure",globals(breaklist[i].name_id)->name);
    add_count(b,"line",(long)breaklist[i].line);
    cJSON_AddBoolToObject(b,"active",live);
    cJSON_AddItemToArray(list,b);
  }
  /* command.yac has only "UNSET_ BREAKPOINT_" (all breakpoints); the
     manual's "unset breakpoint name line" is a syntax error (2333). */
  cJSON_AddBoolToObject(caps,"unset_one_breakpoint",0);
  cJSON_AddStringToObject(caps,"unset_one_breakpoint_reason",
    "Unavailable in this engine: the grammar accepts only unset breakpoints, "
    "which removes every breakpoint; unset breakpoint name line is a syntax "
    "error (2333). Use Unset all.");
  cJSON_AddBoolToObject(caps,"whereami",1);
}
/* 21ay: which diagnostic builds this engine has.  T prints elapsed times
   only with PROFILING_ENABLED (extern.h: 32-bit x86 GCC or MSVC with
   PROFILING); print profiling counts cycles only with PROF_EVALS; and
   dump_memlist names source lines only with MEMSTRINGS. */
static void add_diagnostic_builds(cJSON *values,int loaded)
{
  cJSON *caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  if(!caps) return;
#ifdef PROFILING_ENABLED
  cJSON_AddBoolToObject(caps,"time_profiling",1);
#else
  cJSON_AddBoolToObject(caps,"time_profiling",0);
#endif
  cJSON_AddStringToObject(caps,"time_profiling_reason",
    "This build has no processor-cycle timers (PROFILING_ENABLED needs 32-bit x86 GCC or MSVC with PROFILING); T prints \"Profiling not enabled on this system.\"");
#ifdef PROF_EVALS
  cJSON_AddBoolToObject(caps,"evaluation_profiling",1);
#else
  cJSON_AddBoolToObject(caps,"evaluation_profiling",0);
#endif
  cJSON_AddStringToObject(caps,"evaluation_profiling_reason",
    "This build is not compiled with PROF_EVALS; print profiling prints \"Evaluation profiling not enabled; compile with PROF_EVALS.\"");
#ifdef MEMSTRINGS
  cJSON_AddBoolToObject(caps,"memory_strings",1);
#else
  cJSON_AddBoolToObject(caps,"memory_strings",0);
#endif
  cJSON_AddStringToObject(caps,"memory_strings_reason",
    "Without MEMSTRINGS, dump_memlist lists block sizes and addresses but not their source files and lines.");
  (void)loaded;
}
/* 21az: platform and developer switches, read from their owner globals.
   mpi_debug has an effect only in the MPI build (MPI_EVOLVER). */
static void add_platform_settings(cJSON *values,int loaded)
{
  cJSON *s,*caps;
  if(!loaded) return;
  caps=cJSON_GetObjectItemCaseSensitive(values,"capabilities");
  s=cJSON_AddObjectToObject(values,"platform_settings");
  cJSON_AddBoolToObject(s,"big_endian",big_endian_flag?1:0);
  cJSON_AddBoolToObject(s,"little_endian",little_endian_flag?1:0);
  cJSON_AddBoolToObject(s,"debug",yydebug?1:0);
  cJSON_AddBoolToObject(s,"itdebug",itdebug?1:0);
  cJSON_AddBoolToObject(s,"memdebug",memdebug?1:0);
  cJSON_AddBoolToObject(s,"assume_oriented",assume_oriented_flag?1:0);
  cJSON_AddBoolToObject(s,"autorecalc",autorecalc_flag?1:0);
  cJSON_AddBoolToObject(s,"mpi_debug",mpi_debug?1:0);
#ifdef MPI_EVOLVER
  cJSON_AddBoolToObject(caps,"mpi",1);
#else
  cJSON_AddBoolToObject(caps,"mpi",0);
  cJSON_AddStringToObject(caps,"mpi_reason",
    "Unavailable: this engine is not the MPI build (MPI_EVOLVER); mpi_debug, "
    "mpi_task, parallel_exec and task_exec need it.");
#endif
}
/* Mesh operation counters (phase 14).  These are exactly the counters the
   interpreter itself keeps and prints ("Edges switched in equiangulation: n"),
   read where web.h declares them.  Nothing here computes, resets or reports
   anything: web.counts_reported and web.counts_changed are not touched, so
   publishing them cannot change what the engine prints or when it zeroes a
   counter (D-008, D-025).

   What one of these numbers means is the engine's own meaning: a counter is
   zeroed when that operation next runs after having been reported, so the
   value at a boundary is the count from the most recent batch of that
   operation.  An operation whose element generator matched nothing runs no
   element and therefore leaves the previous value standing; the client is told
   this rather than left to assume a fresh zero.  An operation that changes no
   element count at all - equiangulation is the plain case - is visible here
   and nowhere else in the published state.

   This is an optional additive v1 field: no message type, required field,
   limit or state semantic changes, and a client that ignores it behaves
   exactly as before.  It is published only while a model is loaded; its
   absence means unknown, never zero. */
static void add_mesh_counts(cJSON *values,int loaded)
{
  cJSON *m;
  if(!loaded) return;
  m=cJSON_AddObjectToObject(values,"mesh_counts");
  add_count(m,"equiangulations",(long)web.equi_count);
  add_count(m,"edge_refines",(long)web.edge_refine_count);
  add_count(m,"facet_refines",(long)web.facet_refine_count);
  add_count(m,"edge_deletes",(long)web.edge_delete_count);
  add_count(m,"facet_deletes",(long)web.facet_delete_count);
  add_count(m,"vertex_dissolves",(long)web.vertex_dissolve_count);
  add_count(m,"edge_dissolves",(long)web.edge_dissolve_count);
  add_count(m,"facet_dissolves",(long)web.facet_dissolve_count);
  add_count(m,"body_dissolves",(long)web.body_dissolve_count);
  add_count(m,"vertex_pops",(long)web.vertex_pop_count);
  add_count(m,"edge_pops",(long)web.edge_pop_count);
  add_count(m,"pop_tri_to_edge",(long)web.pop_tri_to_edge_count);
  add_count(m,"pop_edge_to_tri",(long)web.pop_edge_to_tri_count);
  add_count(m,"pop_quad_to_quad",(long)web.pop_quad_to_quad_count);
  add_count(m,"edgeswaps",(long)web.edgeswap_count);
  add_count(m,"t1_edgeswaps",(long)web.t1_edgeswap_count);
  add_count(m,"notches",(long)web.notch_count);
}
/* ---- Element pages (phase 12) --------------------------------------------
   One bounded page of one element type, or one bounded list of packed IDs,
   answered on the existing state_snapshot at the same owner boundary as the
   rest of the state.  Everything here reads `web` through the ordinary
   accessors and reports stored values; nothing recalculates, exactly as the
   phase-07 state route does (D-025).  The user-facing index is ordinal+1,
   which is what `vertex[k]` and the `id` attribute mean (evaltree.c ID_). */
static void add_int(cJSON *o,const char *key,long n)
{
  char text[32];
  snprintf(text,sizeof(text),"%ld",n);
  cJSON_AddStringToObject(o,key,text);
}
static int bridge_element_type(const char *word)
{
  if(!word) return -1;
  if(!strcmp(word,"vertex")) return VERTEX;
  if(!strcmp(word,"edge")) return EDGE;
  if(!strcmp(word,"facet")) return FACET;
  if(!strcmp(word,"body")) return BODY;
  if(!strcmp(word,"facetedge")) return FACETEDGE;
  return -1;
}
static const char *bridge_type_word(int type)
{
  switch(type) {
    case VERTEX: return "vertex";
    case EDGE: return "edge";
    case FACET: return "facet";
    case BODY: return "body";
    case FACETEDGE: return "facetedge";
  }
  return "unknown";
}
/* A reference the client can both display and use to build a command: the
   packed ID it must quote back, and the ordinal the command language takes. */
static void add_ref(cJSON *o,const char *key,element_id id)
{
  cJSON *r=cJSON_AddObjectToObject(o,key);
  add_id(r,"id",id);
  if(valid_id(id)) {
    add_count(r,"ordinal",(long)ordinal(id)+1);
    cJSON_AddStringToObject(r,"type",bridge_type_word(id_type(id)));
    cJSON_AddBoolToObject(r,"inverted",inverted(id)?1:0);
  } else cJSON_AddBoolToObject(r,"null",1);
}
static void add_constraint_list(cJSON *e,conmap_t *conmap)
{
  cJSON *list=cJSON_AddArrayToObject(e,"constraints");
  int i;
  for(i=1;i<=(int)conmap[0] && i<=MAXCONPER;i++) {
    struct constraint *con=get_constraint(conmap[i]);
    cJSON *c=cJSON_CreateObject();
    add_count(c,"number",(long)(conmap[i]&CONMASK));
    if(con->attr & NAMED_THING) cJSON_AddStringToObject(c,"name",con->name);
    cJSON_AddBoolToObject(c,"global",(con->attr & GLOBAL)?1:0);
    cJSON_AddItemToArray(list,c);
  }
}
/* The stored valence is a scratch count of the string force pass, so count
   the topology as the `valence` attribute does (get_vertex_attr_valence):
   facets in the simplex model, edges otherwise.  Its walkers raise kb_error
   on a broken ring, which must not unwind a snapshot; -1 says unavailable. */
static long bridge_vertex_valence(vertex_id v_id)
{
  ATTR attr=get_vattr(v_id);
  long n=0;
  if(web.representation==SIMPLEX) {
    facet_id first=get_vertex_first_facet(v_id),f_id=first;
    if(attr & Q_MIDFACET) return 1;
    if(!valid_id(first)) return 0;
    do {
      if(++n>(long)web.skel[FACET].count) return -1;
      f_id=get_next_vertex_facet(v_id,f_id);
      if(!valid_id(f_id)) return -1;
    } while(!equal_element(f_id,first));
  } else {
    edge_id first=get_vertex_edge(v_id),e_id=first;
    if(attr & (Q_MIDPOINT|Q_MIDEDGE)) return 1;
    if(!valid_element(first)) return 0;
    do {
      if(++n>2*(long)web.skel[EDGE].count) return -1;
      e_id=get_next_tail_edge(e_id);
      if(!valid_id(e_id)) return -1;
    } while(!equal_id(e_id,first));
  }
  return n;
}
/* The corners of a facet with an edge loop.  A string facet can have any
   number of edges, and a corner object costs 21 of the 2048 JSON values of a
   frame, so only the first BRIDGE_CORNERS are objects.  A longer or an open
   loop also carries the whole loop as two strings, vertex ordinals and signed
   edge ordinals as a datafile lists them, and a digest of every oriented ID.
   A loop too long for the strings keeps the digest and the count, and
   corners_complete says whether the entry lists every corner. */
#define BRIDGE_CORNERS 12
#define BRIDGE_CORNER_TEXT 16000
static void bridge_digest(uint64_t *h,uint64_t id)
{
  int i;
  for(i=0;i<8;i++) { *h^=(id>>(8*i))&0xFF; *h*=((uint64_t)1<<40)+0x1B3; }
}
static void add_facet_loop(cJSON *e,cJSON *corners,facet_id f_id)
{
  facetedge_id start=get_facet_fe(f_id),fe=start,last=start,prev;
  long count=0,most=(long)web.skel[FACETEDGE].count,back=0;
  uint64_t digest=((uint64_t)0xCBF29CE4<<32)+0x84222325;
  char *vtext,*etext,hex[24];
  size_t vused=0,eused=0;
  int closed=0,fits=1;
  if(!valid_id(start)) return;
  /* An open loop starts at the edge that has no predecessor. */
  for(prev=get_prev_edge(start);valid_id(prev) && !equal_id(prev,start) &&
      back<most;prev=get_prev_edge(prev),back++) fe=prev;
  if(valid_id(prev)) fe=start; else start=fe;
  vtext=(char *)cJSON_malloc(BRIDGE_CORNER_TEXT);
  etext=(char *)cJSON_malloc(BRIDGE_CORNER_TEXT);
  if(!vtext || !etext) fits=0;
  else vtext[0]=etext[0]=0;
  while(valid_id(fe) && count<most) {
    edge_id e_id=get_fe_edge(fe);
    vertex_id v_id=get_fe_tailv(fe);
    if(count<BRIDGE_CORNERS) {
      cJSON *c=cJSON_CreateObject();
      add_ref(c,"vertex",v_id);
      add_ref(c,"edge",e_id);
      cJSON_AddItemToArray(corners,c);
    }
    bridge_digest(&digest,(uint64_t)v_id); bridge_digest(&digest,(uint64_t)e_id);
    if(fits) {
      vused+=sprintf(vtext+vused,"%s%ld",count?" ":"",(long)ordinal(v_id)+1);
      eused+=sprintf(etext+eused,"%s%s%ld",count?" ":"",
          inverted(e_id)?"-":"",(long)ordinal(e_id)+1);
      if(vused+32>BRIDGE_CORNER_TEXT ||
          eused+32>BRIDGE_CORNER_TEXT) fits=0;
    }
    count++; last=fe;
    fe=get_next_edge(fe);
    if(equal_id(fe,start)) { closed=1; break; }
  }
  if(!closed && !valid_id(fe)) {
    vertex_id v_id=get_fe_headv(last);
    bridge_digest(&digest,(uint64_t)v_id);
    if(fits) sprintf(vtext+vused," %ld",(long)ordinal(v_id)+1);
  } else if(!closed) fits=0;    /* a ring that never closes is not a loop */
  if(!closed || count>BRIDGE_CORNERS) {
    add_count(e,"corner_count",count);
    snprintf(hex,sizeof(hex),"%08lx%08lx",(unsigned long)(digest>>32),
        (unsigned long)(digest&0xFFFFFFFFUL));
    cJSON_AddStringToObject(e,"corner_digest",hex);
    cJSON_AddBoolToObject(e,"corners_open",closed?0:1);
    cJSON_AddBoolToObject(e,"corners_complete",fits);
    if(fits) {
      cJSON_AddStringToObject(e,"corner_vertices",vtext);
      cJSON_AddStringToObject(e,"corner_edges",etext);
    }
  }
  cJSON_free(vtext); cJSON_free(etext);
}
/* The fingerprint a client stores with a selection.  A storage slot that was
   freed and reused carries a different lineage or a different neighbourhood,
   so a client that revalidates after every revision cannot edit the element
   that replaced the one it picked (D-011, D-042). */
static void add_element_entry(cJSON *list,int type,element_id id)
{
  cJSON *e=cJSON_CreateObject();
  int i;
  add_id(e,"id",id);
  cJSON_AddStringToObject(e,"type",bridge_type_word(type));
  add_count(e,"ordinal",(long)ordinal(id)+1);
  cJSON_AddBoolToObject(e,"inverted",inverted(id)?1:0);
  if(!valid_element(id)) {
    cJSON_AddBoolToObject(e,"valid",0);
    cJSON_AddItemToArray(list,e);
    return;
  }
  cJSON_AddBoolToObject(e,"valid",1);
  add_id(e,"original",get_original(id));
  switch(type) {
    case VERTEX: {
      vertex_id v_id=id;
      ATTR attr=get_vattr(v_id);
      cJSON *coords=cJSON_AddArrayToObject(e,"coordinates");
      REAL *x=get_coord(v_id);
      char text[64];
      for(i=0;i<web.sdim;i++) {
        bridge_real_text(x[i],text,sizeof(text));
        cJSON_AddItemToArray(coords,cJSON_CreateString(text));
      }
      cJSON_AddBoolToObject(e,"fixed",(attr & FIXED)?1:0);
      /* 21an: the vertex flags `set` and `unset` change (evaltree.c). */
      cJSON_AddBoolToObject(e,"bare",(attr & BARE_NAKED)?1:0);
      cJSON_AddBoolToObject(e,"hit_partner",(attr & HIT_PARTNER)?1:0);
      { long valence=bridge_vertex_valence(v_id);
        if(valence>=0) add_count(e,"valence",valence); }
      if(attr & BOUNDARY) {
        /* A vertex on a parametric boundary is stored as its boundary
           parameters; its coordinates are what the boundary's coordinate
           functions make of them, which is why both are published. */
        struct boundary *bdry=get_boundary(v_id);
        cJSON *params=cJSON_AddArrayToObject(e,"boundary_parameters");
        REAL *p=get_param(v_id);
        add_count(e,"boundary",(long)get_vertex_boundary_num(v_id));
        cJSON_AddBoolToObject(e,"boundary_negative",(attr & NEGBOUNDARY)?1:0);
        for(i=0;bdry && i<bdry->pcount && i<MAXCOORD;i++) {
          bridge_real_text(p[i],text,sizeof(text));
          cJSON_AddItemToArray(params,cJSON_CreateString(text));
        }
      }
      if(attr & CONSTRAINT) add_constraint_list(e,get_v_constraint_map(v_id));
      break;
    }
    case EDGE: {
      edge_id e_id=id;
      ATTR attr=get_eattr(e_id);
      add_ref(e,"tail",get_edge_tailv(e_id));
      add_ref(e,"head",get_edge_headv(e_id));
      add_real(e,"length",get_edge_length(e_id));
      add_real(e,"density",get_edge_density(e_id));
      add_int(e,"color",(long)get_edge_color(e_id));
      cJSON_AddBoolToObject(e,"fixed",(attr & FIXED)?1:0);
      cJSON_AddBoolToObject(e,"wrapped",(attr & WRAPPED)?1:0);
      /* 21an: the edge flags, the orientation reverse_orientation toggles
         (NEGBOUNDARY, which dump.c lists as `orientation -1`) and, in a
         torus or symmetry group model, the group element wrap_vertex
         composes into it. */
      cJSON_AddBoolToObject(e,"bare",(attr & BARE_NAKED)?1:0);
      cJSON_AddBoolToObject(e,"no_refine",(attr & NO_REFINE)?1:0);
      cJSON_AddBoolToObject(e,"noncontent",(attr & NONCONTENT)?1:0);
      add_int(e,"orientation",(attr & NEGBOUNDARY)?-1L:1L);
      if(web.symmetry_flag) add_int(e,"wrap",(long)get_edge_wrap(e_id));
      if(attr & BOUNDARY) {
        add_count(e,"boundary",(long)get_edge_boundary_num(e_id));
        cJSON_AddBoolToObject(e,"boundary_negative",(attr & NEGBOUNDARY)?1:0);
      }
      if(attr & CONSTRAINT) add_constraint_list(e,get_e_constraint_map(e_id));
      break;
    }
    case FACET: {
      facet_id f_id=id;
      ATTR attr=get_fattr(f_id);
      cJSON *corners=cJSON_AddArrayToObject(e,"corners");
      add_real(e,"area",get_facet_area(f_id));
      add_real(e,"density",get_facet_density(f_id));
      add_int(e,"color",(long)get_facet_color(f_id));
      add_int(e,"back_color",(long)get_facet_backcolor(f_id));
      cJSON_AddBoolToObject(e,"fixed",(attr & FIXED)?1:0);
      /* 21an: the facet flags and orientation, as for edges. */
      cJSON_AddBoolToObject(e,"no_refine",(attr & NO_REFINE)?1:0);
      cJSON_AddBoolToObject(e,"noncontent",(attr & NONCONTENT)?1:0);
      cJSON_AddBoolToObject(e,"nodisplay",(attr & NODISPLAY)?1:0);
      /* SE-FIT E2: graphgen.c draws no transform copies of this facet. */
      cJSON_AddBoolToObject(e,"no_transform",(attr & NO_TRANSFORM)?1:0);
      add_int(e,"orientation",(attr & NEGBOUNDARY)?-1L:1L);
      add_ref(e,"front_body",get_facet_body(f_id));
      add_ref(e,"back_body",get_facet_body(facet_inverse(f_id)));
      if(attr & BOUNDARY) {
        add_count(e,"boundary",(long)get_facet_boundary_num(f_id));
        cJSON_AddBoolToObject(e,"boundary_negative",(attr & NEGBOUNDARY)?1:0);
      }
      if(attr & CONSTRAINT) add_constraint_list(e,get_f_constraint_map(f_id));
      if(web.representation==SIMPLEX) {
        vertex_id *v=get_facet_vertices(f_id);
        int num=(web.modeltype==LAGRANGE)?
            binom_coeff(web.lagrange_order+web.dimension,web.dimension):
            web.dimension+1;
        for(i=0;i<num;i++) {
          cJSON *c=cJSON_CreateObject();
          add_ref(c,"vertex",v[i]);
          cJSON_AddItemToArray(corners,c);
        }
      } else add_facet_loop(e,corners,f_id);
      break;
    }
    case BODY: {
      body_id b_id=id;
      ATTR attr=get_battr(b_id);
      add_real(e,"volume",get_body_volume(b_id));
      cJSON_AddBoolToObject(e,"stale",!body_volume_current(b_id));
      add_real(e,"pressure",get_body_pressure(b_id));
      add_real(e,"target_volume",get_body_fixvol(b_id));
      add_real(e,"volconst",get_body_volconst(b_id));
      cJSON_AddBoolToObject(e,"fixed_volume",(attr & FIXEDVOL)?1:0);
      cJSON_AddBoolToObject(e,"prescribed_pressure",(attr & PRESSURE)?1:0);
      cJSON_AddBoolToObject(e,"outside",
          equal_id(b_id,web.outside_body)?1:0);
      break;
    }
    case FACETEDGE: {
      facetedge_id fe_id=id;
      add_ref(e,"edge",get_fe_edge(fe_id));
      add_ref(e,"facet",get_fe_facet(fe_id));
      add_ref(e,"next_edge",get_next_edge(fe_id));
      add_ref(e,"prev_edge",get_prev_edge(fe_id));
      add_ref(e,"next_facet",get_next_facet(fe_id));
      break;
    }
  }
  cJSON_AddItemToArray(list,e);
}
/* Answers the element request carried by the query being served.  The owner
   is idle at its boundary, so this walks storage exactly as FOR_ALL_* does
   and changes nothing. */
/* A page has to fit inside one control frame, and the receiving parser's v1
   token ceiling is the binding limit, not the byte count.  The page therefore
   spends from the same budget the other detail lists use, and answers with
   however many entries fit, saying so through `more` and `next_offset`.  The
   first entry is always emitted: a client that asked for one element must get
   an answer rather than an empty page it would ask for again. */
static int bridge_keep_entry(cJSON *list,struct bridge_budget *budget)
{
  cJSON *entry=list->child;
  while(entry && entry->next) entry=entry->next;
  if(entry && bridge_spend(budget,bridge_json_tokens(entry),
                                  bridge_json_bytes(entry)+1)) return 1;
  if(entry) {
    cJSON_DetachItemViaPointer(list,entry);
    cJSON_Delete(entry);
  }
  return 0;
}
static void add_element_page(cJSON *values,int loaded,
                             struct bridge_budget *budget)
{
  cJSON *page,*list;
  int type=bridge.query_element_type;
  unsigned listed=0,limit=bridge.query_limit;
  int ord;
  if(type<0) return;
  /* Reserve the page object, keys, counters and type string. Every entry,
     including the first, then pays its actual cost (constraints and space
     dimension can make a vertex larger than the old 64-token estimate). */
  if(!bridge_spend(budget,36,560)) return;
  page=cJSON_AddObjectToObject(values,"element_page");
  cJSON_AddStringToObject(page,"type",bridge_type_word(type));
  list=cJSON_AddArrayToObject(page,"elements");
  if(!loaded) {
    add_count(page,"total",0);
    add_count(page,"offset",0);
    add_count(page,"next_offset",0);
    cJSON_AddBoolToObject(page,"more",0);
    cJSON_AddBoolToObject(page,"model_present",0);
    return;
  }
  cJSON_AddBoolToObject(page,"model_present",1);
  add_count(page,"total",(long)web.skel[type].count);
  /* What the unit of a stored area or volume needs: the measure of a facet or
     a surface is model_length to the power of the dimension. */
  add_count(page,"surface_dimension",(long)web.dimension);
  cJSON_AddStringToObject(page,"representation",
      web.representation==STRING?"string":
      web.representation==SIMPLEX?"simplex":"soapfilm");
  if(bridge.query_id_count) {
    /* An explicit list: every requested ID is answered, in order, including
       the ones that are no longer allocated.  A client learns that its
       selection is gone rather than silently getting a different element.
       IDs that do not fit in the frame are declared: `more` is true and
       `next_offset` is the index in the list of the first unanswered one. */
    unsigned k;
    cJSON_AddBoolToObject(page,"by_id",1);
    add_count(page,"offset",0);
    for(k=0;k<bridge.query_id_count;k++) {
      element_id id=bridge.query_ids[k];
      if(!valid_id(id) || id_type(id)!=type ||
          web.skel[type].count<1 || web.skel[type].max_ord<0 ||
          (uint64_t)(id & OFFSETMASK)>(uint64_t)web.skel[type].max_ord) {
        cJSON *e=cJSON_CreateObject();
        add_id(e,"id",id);
        cJSON_AddStringToObject(e,"type",bridge_type_word(type));
        cJSON_AddBoolToObject(e,"valid",0);
        cJSON_AddBoolToObject(e,"out_of_range",1);
        cJSON_AddItemToArray(list,e);
        if(!bridge_keep_entry(list,budget)) break;
        continue;
      }
      add_element_entry(list,type,id);
      if(!bridge_keep_entry(list,budget)) break;
    }
    add_count(page,"listed",(long)k);
    add_count(page,"next_offset",k<bridge.query_id_count?(long)k:0);
    cJSON_AddBoolToObject(page,"more",k<bridge.query_id_count?1:0);
    return;
  }
  cJSON_AddBoolToObject(page,"by_id",0);
  add_count(page,"offset",(long)bridge.query_offset);
  for(ord=(int)bridge.query_offset;
      ord<=web.skel[type].max_ord && listed<limit;ord++) {
    element_id id=get_ordinal_id(type,ord);
    if(!valid_id(id)) continue;   /* a freed slot is skipped, never renumbered */
    add_element_entry(list,type,id);
    if(!bridge_keep_entry(list,budget)) break;
    listed++;
  }
  add_count(page,"listed",(long)listed);
  add_count(page,"next_offset",(long)ord);
  cJSON_AddBoolToObject(page,"more",ord<=web.skel[type].max_ord?1:0);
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
    attr=get_battr(b_id);
    entry=cJSON_CreateObject();
    add_id(entry,"id",b_id);
    add_count(entry,"ordinal",(long)ordinal(b_id)+1);
    add_real(entry,"volume",get_body_volume(b_id));
    cJSON_AddBoolToObject(entry,"stale",!body_volume_current(b_id));
    add_real(entry,"pressure",get_body_pressure(b_id));
    add_real(entry,"target_volume",get_body_fixvol(b_id));
    add_real(entry,"volconst",get_body_volconst(b_id));
    cJSON_AddBoolToObject(entry,"fixed_volume",(attr & FIXEDVOL)?1:0);
    cJSON_AddBoolToObject(entry,"prescribed_pressure",(attr & PRESSURE)?1:0);
    if(!bridge_add_entry(list,entry,budget)) break;
    listed++;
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
    if(!bridge_add_entry(list,entry,budget)) break;
    listed++;
  }
  add_count(values,"parameters_listed",listed);
}
/* Source assistance reads the interpreter's symbol tables.  It is deliberately
   metadata only: the GUI neither tokenizes declarations nor infers callable
   signatures from source text. */
/* A complete signature costs many JSON tokens. Keep omitted identifiers
   together in one string so the console can still complete their names. */
struct symbol_names { char text[EVG_TEXT_MAX+1]; size_t used; };
static void add_one_symbol(cJSON *list,struct global *g,int permanent,
    struct bridge_budget *budget,long *listed,struct symbol_names *extra)
{
  cJSON *entry,*args; struct locallist_t *locals; int i,n;
  const char *kind="variable",*type="unknown";
  if(!(g->flags & GLOB_USED) || (g->flags & INTERNAL_NAME) || !g->name[0]) return;
  if(g->flags & FUNCTION_NAME) kind="function";
  else if((g->flags & PROCEDURE_NAME) || (g->flags & SUBROUTINE)) kind="procedure";
  else if(g->flags & ARRAY_PARAM) kind="array";
  else if(g->flags & QUANTITY_NAME) kind="quantity";
  else if(g->flags & METHOD_NAME) kind="method_instance";
  else if(g->flags & CONSTRAINT_NAME) kind="constraint";
  else if(g->flags & BOUNDARY_NAME) kind="boundary";
  else if(g->flags & STRINGVAL) kind="string";
  n=((g->flags & (FUNCTION_NAME|PROCEDURE_NAME))?g->attr.procstuff.argcount:0);
  if(g->type>0 && g->type<NUMDATATYPES) type=datatype_name[g->type];
  entry=cJSON_CreateObject();
  cJSON_AddStringToObject(entry,"name",g->name);
  cJSON_AddStringToObject(entry,"kind",kind);
  cJSON_AddStringToObject(entry,"type",type);
  cJSON_AddBoolToObject(entry,"permanent",permanent?1:0);
  cJSON_AddBoolToObject(entry,"read_only",(g->flags & READONLY)?1:0);
  if(g->flags & (FUNCTION_NAME|PROCEDURE_NAME|SUBROUTINE)) {
    add_count(entry,"arg_count",(long)n);
    args=cJSON_AddArrayToObject(entry,"arguments");
    locals=g->attr.procstuff.locals;
    for(i=0;i<n;i++) {
      cJSON *arg=cJSON_CreateObject(); struct global *a=0;
      char fallback[32];
      if(locals && i<locals->count) a=&locals->list[i].g;
      snprintf(fallback,sizeof(fallback),"arg%d",i+1);
      cJSON_AddStringToObject(arg,"name",a && a->name[0]?a->name:fallback);
      cJSON_AddStringToObject(arg,"type",a && a->type>0 && a->type<NUMDATATYPES?
          datatype_name[a->type]:"real");
      cJSON_AddItemToArray(args,arg);
    }
  }
  if(bridge_add_entry(list,entry,budget)) { (*listed)++; return; }
  { size_t len=strlen(g->name), needed=len+(extra->used?1:0);
    if(extra->used+needed<=EVG_TEXT_MAX && budget->bytes>=(long)needed) {
      if(extra->used) extra->text[extra->used++]=' ';
      memcpy(extra->text+extra->used,g->name,len+1);
      extra->used+=len; budget->bytes-=(long)needed;
    }
  }
}
static void add_symbols(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"symbols"); int i; long listed=0;
  struct symbol_names extra; extra.used=0;
  for(i=0;i<web.global_count;i++)
    add_one_symbol(list,globals(i),0,budget,&listed,&extra);
  for(i=0;i<web.perm_global_count;i++)
    add_one_symbol(list,perm_globals(i),1,budget,&listed,&extra);
  if(extra.used) cJSON_AddStringToObject(values,"extra_symbol_names",extra.text);
  add_count(values,"symbols_listed",listed);
}
/* ---- Constraint and boundary declarations (phase 15) ---------------------
   The model's own declared constraints and parametric boundaries, read where
   `dump.c` list_constraint()/list_boundary() read them, so what the panel
   shows and what `list constraint` prints are the same declaration.  Nothing
   is evaluated: a formula is printed as source text through the interpreter's
   own printer, never computed at a coordinate (D-008, D-025).

   A formula is bounded text.  print_express() returns its own working buffer
   and breaks long expressions across lines; the text is copied out at once,
   the line breaks are folded to single spaces so the value stays one display
   string, and anything past BRIDGE_FORMULA_CHARS is dropped with a
   `<key>_truncated` flag beside it.  The declaration is never the authority
   for a number - it is the source text of a rule - so a truncated tail costs
   the client nothing it could not read with `list constraint`. */
#define BRIDGE_FORMULA_CHARS 240
static void add_formula(cJSON *o,const char *key,struct expnode *e,int pchar)
{
  char text[BRIDGE_FORMULA_CHARS+1],flag[64];
  const char *src;
  size_t n=0;
  int spaced=0;
  if(!e || !e->root) return;
  src=print_express(e,pchar);
  if(!src) return;
  /* One pass, copying out of the printer's buffer before anything else can
     use it, folding each run of white space to one space. */
  for(;*src && n<BRIDGE_FORMULA_CHARS;src++) {
    if(*src=='\n' || *src=='\r' || *src=='\t' || *src==' ') {
      if(!n || spaced) continue;
      text[n++]=' '; spaced=1; continue;
    }
    text[n++]=*src; spaced=0;
  }
  while(n && text[n-1]==' ') n--;
  text[n]='\0';
  cJSON_AddStringToObject(o,key,text);
  if(*src) {
    snprintf(flag,sizeof(flag),"%s_truncated",key);
    cJSON_AddBoolToObject(o,flag,1);
  }
}
/* The level-set constraints the model declares.  Constraint 0 is the engine's
   own placeholder, and a slot that is not IN_USE is not a declaration, so
   both are skipped exactly as top_dump() skips them. */
static void add_constraints(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"constraints");
  int i; long listed=0;
  for(i=0;i<web.maxcon;i++) {
    struct constraint *con=get_constraint(i);
    cJSON *entry;
    if(!(con->attr & IN_USE)) continue;
    entry=cJSON_CreateObject();
    add_count(entry,"number",(long)i);
    if(con->attr & NAMED_THING) cJSON_AddStringToObject(entry,"name",con->name);
    cJSON_AddBoolToObject(entry,"global",(con->attr & GLOBAL)?1:0);
    cJSON_AddBoolToObject(entry,"nonnegative",(con->attr & NONNEGATIVE)?1:0);
    cJSON_AddBoolToObject(entry,"nonpositive",(con->attr & NONPOSITIVE)?1:0);
    cJSON_AddBoolToObject(entry,"convex",(con->attr & B_CONVEX)?1:0);
    cJSON_AddBoolToObject(entry,"nonwall",(con->attr & NONWALL)?1:0);
    cJSON_AddBoolToObject(entry,"energy",(con->attr & CON_ENERGY)?1:0);
    cJSON_AddBoolToObject(entry,"content",(con->attr & CON_CONTENT)?1:0);
    cJSON_AddBoolToObject(entry,"quantity_energy",
        (con->attr & USURPED_BY_QUANTITY)?1:0);
    add_content_rank(entry,con->content_rank);
    add_formula(entry,"formula",con->formula,'X');
    if(!bridge_add_entry(list,entry,budget)) break;
    listed++;
  }
  add_count(values,"constraints_listed",listed);
}
/* The parametric boundaries the model declares, with the coordinate functions
   that turn a vertex's boundary parameters into its position. */
static void add_boundaries(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"boundaries");
  int i,j; long listed=0;
  for(i=0;i<web.bdrymax;i++) {
    struct boundary *bdry=web.boundaries+i;
    cJSON *entry,*coords;
    if(!(bdry->attr & IN_USE)) continue;
    entry=cJSON_CreateObject();
    add_count(entry,"number",(long)i);
    if(bdry->attr & NAMED_THING) cJSON_AddStringToObject(entry,"name",bdry->name);
    add_count(entry,"parameters",(long)bdry->pcount);
    cJSON_AddBoolToObject(entry,"convex",(bdry->attr & B_CONVEX)?1:0);
    cJSON_AddBoolToObject(entry,"nonwall",(bdry->attr & NONWALL)?1:0);
    cJSON_AddBoolToObject(entry,"partner_hitting",
        (bdry->attr & PARTNER_HITTING)?1:0);
    cJSON_AddBoolToObject(entry,"energy",(bdry->attr & CON_ENERGY)?1:0);
    cJSON_AddBoolToObject(entry,"content",(bdry->attr & CON_CONTENT)?1:0);
    add_content_rank(entry,bdry->content_rank);
    coords=cJSON_AddArrayToObject(entry,"coordinates");
    for(j=0;j<web.sdim;j++) {
      cJSON *c=cJSON_CreateObject();
      add_count(c,"index",(long)j+1);
      add_formula(c,"formula",bdry->coordf[j],'P');
      cJSON_AddItemToArray(coords,c);
    }
    if(!bridge_add_entry(list,entry,budget)) break;
    listed++;
  }
  add_count(values,"boundaries_listed",listed);
}
static long bridge_constraint_count(void)
{
  int i; long n=0;
  for(i=0;i<web.maxcon;i++) if(get_constraint(i)->attr & IN_USE) n++;
  return n;
}
static long bridge_boundary_count(void)
{
  int i; long n=0;
  for(i=0;i<web.bdrymax;i++) if(web.boundaries[i].attr & IN_USE) n++;
  return n;
}
static void add_quantities(cJSON *values,struct bridge_budget *budget)
{
  cJSON *list=cJSON_AddArrayToObject(values,"quantities");
  int k; long listed=0;
  for(k=0;k<gen_quant_count;k++) {
    struct gen_quant *q=GEN_QUANT(k);
    cJSON *entry;
    if(q->flags & Q_DELETED) continue;
    cJSON *methods;
    int j;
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
    add_real(entry,"tolerance",q->tolerance);
    add_real(entry,"volconst",q->volconst);
    add_real(entry,"absolute_total",q->abstotal);
    add_count(entry,"method_count",(long)q->method_count);
    cJSON_AddBoolToObject(entry,"default_quantity",
        (q->flags & DEFAULT_QUANTITY)?1:0);
    cJSON_AddBoolToObject(entry,"stale",!value_current(q->timestamp));
    methods=cJSON_AddArrayToObject(entry,"methods");
    for(j=0;j<q->method_count;j++) {
      int number=abs(q->meth_inst[j]);
      struct method_instance *mi=METH_INSTANCE(number);
      struct gen_quant_method *gm=basic_gen_methods+mi->gen_method;
      cJSON *method=cJSON_CreateObject();
      cJSON_AddStringToObject(method,"name",mi->name);
      add_count(method,"index",(long)number);
      cJSON_AddStringToObject(method,"method",gm->name);
      cJSON_AddStringToObject(method,"element_type",
          mi->type==VERTEX?"vertex":mi->type==EDGE?"edge":
          mi->type==FACET?"facet":mi->type==BODY?"body":
          mi->type==FACETEDGE?"facetedge":"unknown");
      add_real(method,"value",mi->value);
      add_real(method,"modulus",mi->modulus);
      cJSON_AddBoolToObject(method,"global",(mi->flags & GLOBAL_INST)?1:0);
      cJSON_AddBoolToObject(method,"ignore_constraints",
          (mi->flags & IGNORE_CONSTR)?1:0);
      cJSON_AddBoolToObject(method,"ignore_fixed",
          (mi->flags & IGNORE_FIXED)?1:0);
      cJSON_AddBoolToObject(method,"stale",!value_current(mi->timestamp));
      if(mi->flags & METH_PARAMETER_1)
        add_real(method,"parameter_1",mi->parameter_1);
      if(mi->flags & ELEMENT_MODULUS_FLAG)
        cJSON_AddStringToObject(method,"element_modulus",
            EXTRAS(mi->type)[mi->elmodulus].name);
      cJSON_AddItemToArray(methods,method);
    }
    if(!bridge_add_entry(list,entry,budget)) break;
    listed++;
  }
  add_count(values,"quantities_listed",listed);
}
/* Phase 16 second-order settings.  These are the exact globals read by the
   Hessian implementation and the toggle evaluator.  Publishing them is
   inspection only: in particular it does not allocate or factor a Hessian. */
static void add_second_order(cJSON *values,int loaded)
{
  cJSON *s;
  if(!loaded) return;
  s=cJSON_AddObjectToObject(values,"second_order");
  cJSON_AddBoolToObject(s,"normal",hessian_normal_flag?1:0);
  cJSON_AddBoolToObject(s,"normal_one",hessian_normal_one_flag?1:0);
  cJSON_AddBoolToObject(s,"normal_perp",hessian_normal_perp_flag?1:0);
  cJSON_AddBoolToObject(s,"double_normal",hessian_double_normal_flag?1:0);
  cJSON_AddBoolToObject(s,"special_normal",hessian_special_normal_flag?1:0);
  cJSON_AddBoolToObject(s,"finite_difference",hessian_by_diff_flag?1:0);
  cJSON_AddBoolToObject(s,"quiet",hessian_quiet_flag?1:0);
  cJSON_AddBoolToObject(s,"linear_metric",hessian_linear_metric_flag?1:0);
  cJSON_AddBoolToObject(s,"inverse_metric",web.h_inverse_metric_flag?1:0);
  cJSON_AddBoolToObject(s,"quantities_only",quantities_only_flag?1:0);
  cJSON_AddBoolToObject(s,"bunch_kaufman",BK_flag?1:0);
  cJSON_AddBoolToObject(s,"squared_gradient",min_square_grad_flag?1:0);
  cJSON_AddBoolToObject(s,"force_positive_definite",make_pos_def_flag?1:0);
  cJSON_AddBoolToObject(s,"sparse_constraints",sparse_constraints_flag?1:0);
  cJSON_AddBoolToObject(s,"function_quantity_sparse",
      quantity_function_sparse_flag?1:0);
  cJSON_AddStringToObject(s,"augmented_hessian",
      augmented_hessian_flag<0?"automatic":augmented_hessian_flag?"on":"off");
  cJSON_AddStringToObject(s,"factorizer",
      ysmp_flag==METIS_FACTORING?"metis":
      ysmp_flag==MINDEG_FACTORING?"minimal_degree":"ysmp");
  add_real(s,"epsilon",hessian_epsilon);
  add_real(s,"slant_cutoff",hessian_slant_cutoff);
  /* 21at: metric_convert/metric_conversion, the hessian_menu M toggle, and
     the eigenvalue the menu, eigenprobe and saddle last stored. */
  cJSON_AddBoolToObject(s,"metric_convert",metric_convert_flag?1:0);
  cJSON_AddBoolToObject(s,"move_constraints",hess_move_con_flag?1:0);
  add_real(s,"last_eigenvalue",last_eigenvalue);
  /* UI sweep (D-257): the preconditions the engine itself tests before it
     refuses.  pressures_valid is hessian_legal()'s test (hessian.c, ERROR
     1606); finite_difference_allowed is the hessian_diff toggle's test
     (evalmore.c, ERROR 3902); special_normal_vector_set is the
     hessian_special_normal toggle's test (evalmore.c, ERROR 3835).
     count_fixed_vol() (utility.c) only counts; nothing is evaluated. */
  { int fixed=count_fixed_vol();
    cJSON_AddBoolToObject(s,"pressures_valid",
        (!fixed || pressure_set_flag || web.pressure_flag)?1:0);
    cJSON_AddBoolToObject(s,"finite_difference_allowed",
        (web.pressure_flag || !fixed)?1:0);
  }
  cJSON_AddBoolToObject(s,"special_normal_vector_set",
      hessian_special_normal_expr[0].start!=NULL?1:0);
  /* Result of the last solve command (solve.c).  Every solve that ran does
     a step or ends with another status, so status 0 without steps means that
     none ran on this model, and the fields are left out. */
  if(solve_status!=SOLVE_CONVERGED || solve_steps>0) {
    add_count(s,"solve_status",(long)solve_status);
    add_count(s,"solve_steps",(long)solve_steps);
    add_real(s,"solve_decrement",solve_decrement);
  }
  cJSON_AddBoolToObject(s,"solve_name_taken",solve_name_taken()?1:0);
}
/* Display settings (phase 17, D-055).  Every field is read straight from the
   global the graphics pipeline itself branches on: `graphgen.c` for clipping,
   slicing, torus display mode and view-transform expansion, `grapher.c` for
   the `show_trans` visibility flags, and the toggle handlers in `evalmore.c`
   for the appearance flags.  Nothing here calls `graphgen()`, `resize()`,
   `update_display()` or anything else that would generate a picture, so
   publishing display state perturbs no number and produces no geometry
   (D-008, D-025).

   `screen_graphics` is false in this headless engine, so a setting that only
   a screen backend reads is still published - it is real engine state, and a
   client has to be able to say "set, but this build draws nothing with it"
   rather than pretend it does not exist.  Backend-only state that lives
   inside a backend rather than in the engine (glutgraph's per-thread
   `facetshow_flag`, for instance) is deliberately absent: the engine does not
   have it to publish.

   This is an optional additive v1 field: no message type, required field,
   limit or state semantic changes, and a client that ignores it behaves
   exactly as before.  It is published only while a model is loaded; its
   absence means unknown, never a default. */
static void add_display(cJSON *values,int loaded,struct bridge_budget *budget)
{
  cJSON *d,*rows,*row;
  int i,j,sdim;
  if(!loaded) return;
  d=cJSON_AddObjectToObject(values,"display");
  sdim=SDIM;
  /* 21ai: current view at the owner boundary, independent of redisplay.
     Ordinary view_matrix stores need not produce a new geometry snapshot. */
  add_count(d,"view_dimension",(long)HOMDIM);
  rows=cJSON_AddArrayToObject(d,"view_matrix");
  for(i=0;i<HOMDIM;i++) for(j=0;j<HOMDIM;j++) {
    char text[64];
    bridge_real_text(view[i][j],text,sizeof(text));
    cJSON_AddItemToArray(rows,cJSON_CreateString(text));
  }
  /* 21ah1: owner text IDs and window coordinates, never client annotations.
     Spend the shared detail budget before other lists. Escaping may cost six
     bytes per input byte; omit whole entries rather than truncate a string. */
  rows=cJSON_AddArrayToObject(d,"texts");
  {
    int omitted=0;
    char filename[sizeof(cmapname)+1];
    memcpy(filename,cmapname,sizeof(cmapname));
    filename[sizeof(cmapname)]=0;
    cJSON_AddStringToObject(d,"colorfile",filename);
    add_count(d,"text_count",(long)display_text_count);
    add_count(d,"text_id_limit",(long)MAXTEXTS);
    for(i=0;i<MAXTEXTS;i++) {
      if(!text_chunks[i].text) continue;
      if(!bridge_spend(budget,12,240+6*(long)strlen(text_chunks[i].text))) {
        omitted=1; continue;
      }
      row=cJSON_CreateObject();
      add_count(row,"id",(long)i+1);
      add_real(row,"x",text_chunks[i].start_x);
      add_real(row,"y",text_chunks[i].start_y);
      add_real(row,"size",text_chunks[i].vsize); /* 2.70 height, window units */
      cJSON_AddStringToObject(row,"text",text_chunks[i].text);
      cJSON_AddItemToArray(rows,row);
    }
    cJSON_AddBoolToObject(d,"texts_truncated",omitted);
  }
  /* --- clipping and slicing (graphgen.c clip_facet/slice_facet) --------- */
  cJSON_AddBoolToObject(d,"clip_view",clip_view_flag?1:0);
  cJSON_AddBoolToObject(d,"slice_view",slice_view_flag?1:0);
  add_count(d,"clip_plane_count",(long)MAXCLIPS);
  add_count(d,"coefficients_per_plane",(long)(sdim+1));
  /* Every plane is applied on every pass; an all-zero row leaves every point
     inside, which is why the engine needs no separate count.  The rows are
     published as the command language indexes them: clip_coeff[i][j] with
     both indices one-based. */
  rows=cJSON_AddArrayToObject(d,"clip_coeff");
  for(i=0;i<MAXCLIPS;i++) {
    row=cJSON_CreateArray();
    for(j=0;j<=sdim;j++) {
      char text[64];
      bridge_real_text(clip_coeff[i][j],text,sizeof(text));
      cJSON_AddItemToArray(row,cJSON_CreateString(text));
    }
    cJSON_AddItemToArray(rows,row);
  }
  row=cJSON_AddArrayToObject(d,"slice_coeff");
  for(j=0;j<=sdim;j++) {
    char text[64];
    bridge_real_text(slice_coeff[j],text,sizeof(text));
    cJSON_AddItemToArray(row,cJSON_CreateString(text));
  }
  /* --- periodic and symmetry copies (graphgen.c transform expansion) ---- */
  cJSON_AddStringToObject(d,"torus_display_mode",
      torus_display_mode==TORUS_RAW_MODE?"raw":
      torus_display_mode==TORUS_CONNECTED_MODE?"connected":
      torus_display_mode==TORUS_CLIPPED_MODE?"clipped":"default");
  cJSON_AddBoolToObject(d,"transforms",transforms_flag?1:0);
  add_count(d,"transform_count",(long)transform_count);
  add_count(d,"transform_depth",(long)transform_depth);
  cJSON_AddStringToObject(d,"transform_expr",transform_expr);
  add_count(d,"transform_generator_count",(long)transform_gen_count);
  cJSON_AddBoolToObject(d,"transform_swap_colors",transform_colors_flag?1:0);
  rows=cJSON_AddArrayToObject(d,"view_transform_swap_colors");
  {
    int count=globals(view_transform_swap_colors_global)->attr.arrayptr->datacount;
    add_count(d,"transform_color_count",(long)count);
    for(i=0;i<count;i++) {
      char text[32];
      if(!bridge_spend(budget,2,48)) break;
      sprintf(text,"%d",transform_colors[i]);
      cJSON_AddItemToArray(rows,cJSON_CreateString(text));
    }
    cJSON_AddBoolToObject(d,"transform_colors_truncated",i<count);
  }
  /* 21ah2: whole read-only period matrices or explicit budget omissions. */
  cJSON_AddBoolToObject(d,"periods_available",web.torus_flag &&
    web.torus_period && web.inverse_periods);
  if(web.torus_flag && web.torus_period && web.inverse_periods) {
    const char *names[2]={"torus_periods","inverse_periods"};
    int a,complete=bridge_spend(budget,4*sdim*sdim+8,
      160*sdim*sdim+160);
    cJSON_AddBoolToObject(d,"periods_truncated",!complete);
    if(complete) for(a=0;a<2;a++) {
      rows=cJSON_AddArrayToObject(d,names[a]);
      for(i=0;i<sdim;i++) {
        row=cJSON_CreateArray();
        for(j=0;j<sdim;j++) {
          char text[64];
          bridge_real_text(a?web.inverse_periods[i][j]:web.torus_period[i][j],
            text,sizeof(text));
          cJSON_AddItemToArray(row,cJSON_CreateString(text));
        }
        cJSON_AddItemToArray(rows,row);
      }
    }
  }
  /* SE-FIT E2: the exact view transform matrices graphgen.c applies, each
     (sdim+1)x(sdim+1) homogeneous and row-major, for export copies. Whole
     matrices spend the shared detail budget; a cut list says truncated. */
  if(view_transforms && transform_count>0) {
    int t,m=sdim+1,complete=1;
    add_count(d,"view_transform_matrix_count",(long)transform_count);
    rows=cJSON_AddArrayToObject(d,"view_transform_matrices");
    for(t=0;t<transform_count;t++) {
      if(!bridge_spend(budget,(long)m*m+2,40L*m*m+16)) { complete=0; break; }
      row=cJSON_CreateArray();
      for(i=0;i<m;i++) for(j=0;j<m;j++) {
        char text[64];
        bridge_real_text(view_transforms[t][i][j],text,sizeof(text));
        cJSON_AddItemToArray(row,cJSON_CreateString(text));
      }
      cJSON_AddItemToArray(rows,row);
    }
    cJSON_AddBoolToObject(d,"view_transform_matrices_truncated",!complete);
  }
  /* --- element visibility (grapher.c view_transform, reachable by
         show_trans "..." from the ordinary command prompt) --------------- */
  cJSON_AddBoolToObject(d,"edges_shown",edgeshow_flag?1:0);
  cJSON_AddBoolToObject(d,"triple_edges_shown",triple_edgeshow_flag?1:0);
  /* 2.70 removed web.hide_flag and the 'H' toggle: hidden surface is
     always on, so the frozen field reports a constant. */
  cJSON_AddBoolToObject(d,"hidden_surface",1);
  cJSON_AddBoolToObject(d,"bounding_box",box_flag?1:0);
  cJSON_AddBoolToObject(d,"full_bounding_box",full_bounding_box_flag?1:0);
  cJSON_AddBoolToObject(d,"boundary_facets",bdry_showflag?1:0);
  cJSON_AddBoolToObject(d,"no_wall",no_wall_flag?1:0);
  cJSON_AddBoolToObject(d,"ridge_colors",ridge_color_flag?1:0);
  cJSON_AddBoolToObject(d,"show_inner",innerflag?1:0);
  cJSON_AddBoolToObject(d,"show_outer",outerflag?1:0);
  /* --- colours, orientation and shading -------------------------------- */
  cJSON_AddBoolToObject(d,"facet_colors",color_flag?1:0);
  cJSON_AddBoolToObject(d,"rgb_colors",rgb_colors_flag?1:0);
  cJSON_AddBoolToObject(d,"shading",shading_flag?1:0);
  cJSON_AddBoolToObject(d,"backcull",backcull_flag?1:0);
  cJSON_AddBoolToObject(d,"interp_normals",normflag?1:0);
  cJSON_AddBoolToObject(d,"colormap",colorflag?1:0);
  cJSON_AddBoolToObject(d,"thicken",thickenflag?1:0);
  add_real(d,"thickness",thickness);
  add_count(d,"fill_color",(long)fillcolor);
  add_count(d,"background_color",(long)background_color);
  add_real(d,"brightness",brightness);
  /* --- labels ----------------------------------------------------------
     labelflag is tri-state: negative means the PostScript writer has not
     asked yet (lexinit.c sets -1 on every load), 0 none, 1 element IDs,
     2 original IDs. */
  cJSON_AddStringToObject(d,"labels",
      labelflag<0?"unset":
      labelflag==LABEL_ID?"id":
      labelflag==LABEL_ORIG?"original":"none");
  cJSON_AddBoolToObject(d,"grid_lines",gridflag>0?1:0);
  cJSON_AddBoolToObject(d,"crossings",crossingflag>0?1:0);
  cJSON_AddBoolToObject(d,"ps_colors",ps_colorflag>0?1:0);
  cJSON_AddBoolToObject(d,"visibility_test",visibility_test?1:0);
  /* --- projection and higher-order display ----------------------------- */
  cJSON_AddBoolToObject(d,"view_4d",view_4D_flag?1:0);
  cJSON_AddBoolToObject(d,"smooth_graph",smooth_graph_flag?1:0);
  cJSON_AddBoolToObject(d,"bezier_basis",bezier_flag?1:0);
  cJSON_AddBoolToObject(d,"circular_arc_draw",circular_arc_flag?1:0);
  add_real(d,"string_curve_tolerance",string_curve_tolerance);
}
/* Called by the owner with the mutex held. query is the request ID of a
   query_state being answered, or zero for an ordinary boundary publication.
   A snapshot is one control frame, so no partial snapshot can be observed. */
static void snapshot_locked(const char *state,uint64_t query)
{
  cJSON *j,*p,*values,*format,*counts;
  struct bridge_budget budget;
  int numerical=query && bridge.query_numerical;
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
  if(numerical) cJSON_AddStringToObject(values,"detail_profile","numerical");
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
  add_count(counts,"constraints",loaded?bridge_constraint_count():0);
  add_count(counts,"boundaries",loaded?bridge_boundary_count():0);
  if(loaded) {
    add_count(values,"lagrange_order",(long)web.lagrange_order);
    add_count(values,"space_dimension",(long)web.sdim);
    add_count(values,"surface_dimension",(long)web.dimension);
    add_real(values,"total_energy",web.total_energy);
    add_real(values,"total_area",web.total_area);
    add_real(values,"scale",web.scale);
    add_real(values,"ambient_pressure",web.pressure);
    add_real(values,"constraint_tolerance",web.tolerance);
    cJSON_AddBoolToObject(values,"volumes_current",bridge_volumes_current());
    cJSON_AddBoolToObject(values,"values_stale",bridge_values_stale());
    /* 21ao: set by convert_to_quantities, -q or the everything_quantities
       datafile keyword (the read-only internal variable of that name). */
    cJSON_AddBoolToObject(values,"everything_quantities",
        everything_quantities_flag?1:0);
    /* Reserve a nonempty inspection reply before optional display/detail
       lists. Explicit ID queries reserve every requested identity. */
    if(query && bridge.query_element_type>=0) {
      struct bridge_budget required;
      unsigned limit=bridge.query_limit;
      cJSON *page;
      required.tokens=2048; required.bytes=EVG_CONTROL_MAX;
      required.truncated=0;
      bridge.query_limit=1;
      add_element_page(values,loaded,&required);
      bridge.query_limit=limit;
      page=cJSON_GetObjectItemCaseSensitive(values,"element_page");
      if(page) bridge_spend(&budget,bridge_json_tokens(page)+37,
                                       bridge_json_bytes(page)+561);
    }
    if(!numerical) add_display(values,loaded,&budget);
  }
  add_capabilities(values,loaded);
  if(system_result_known)
    cJSON_AddNumberToObject(values,"last_system_status",system_result);
  add_redefined_letters(values,loaded);
  add_working_directory(values);
  /* 21af: publish the owner flags, not an inferred result of a command.
     start_*logfile may report fopen failure only on stderr. */
  {
    cJSON *logs=cJSON_AddObjectToObject(values,"session_logs");
    cJSON *transcript=cJSON_AddObjectToObject(logs,"transcript");
    cJSON *keys=cJSON_AddObjectToObject(logs,"keystrokes");
    cJSON_AddBoolToObject(transcript,"active",logfile_flag?1:0);
    cJSON_AddStringToObject(transcript,"path",logfilename);
    cJSON_AddBoolToObject(keys,"active",keylogfile_flag?1:0);
    cJSON_AddStringToObject(keys,"path",keylogfilename);
    cJSON_AddBoolToObject(logs,"legacy_commands_active",logfd?1:0);
  }
  add_solver(values,loaded);
  add_topology_settings(values,loaded);
  add_curvature_settings(values,loaded);
  add_flow_settings(values,loaded);
  add_numeric_settings(values,loaded);
  add_output_settings(values,loaded);
  add_breakpoints(values,loaded);
  add_diagnostic_builds(values,loaded);
  add_platform_settings(values,loaded);
  add_second_order(values,loaded);
  add_mesh_counts(values,loaded);
  if (loaded) {
    cJSON_AddBoolToObject(values,"gravity_enabled",web.gravflag != 0);
    add_real(values,"gravity_constant",web.grav_const);
  }
  /* Measure the complete fixed snapshot, not a stale estimate of its
     overhead. Reserve the six list containers/counters, truncation flag
     and slack for the page metadata before spending on detail entries. */
  bridge_snapshot_budget(j,&budget,64);
  if(loaded) {
    add_bodies(values,&budget);
    add_parameters(values,&budget);
    if(!numerical) add_symbols(values,&budget);
    add_quantities(values,&budget);
    add_constraints(values,&budget);
    add_boundaries(values,&budget);
  }
  /* An element page is published only in answer to the query that asked for
     one, never on an ordinary boundary snapshot. */
  if(query) {
    cJSON_DeleteItemFromObjectCaseSensitive(values,"element_page");
    bridge_snapshot_budget(j,&budget,2);
    add_element_page(values,loaded,&budget);
  }
  cJSON_AddBoolToObject(values,"detail_truncated",budget.truncated);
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
  /* Phase 22: wait for byte room too.  96 full chunks are 6 MB, more than
     the 4 MB queue budget, and a control frame queued after them (the
     geometry_end or the next snapshot) then failed the session closed:
     a ~24k facet surface with autodisplay ended the engine with code 3.
     Two control frames of headroom stay free for what follows. */
  while((bridge.count>=96 || bridge.queued_bytes+32+n>4*1024*1024-2*EVG_CONTROL_MAX) &&
        !bridge.failed && !bridge.closing) WAIT();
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
  add_count(m,"facet_record_bytes",(long)geom_snap.facet_record_bytes);
  add_count(m,"edge_count",(long)geom_snap.edges);
  add_count(m,"facet_count",(long)geom_snap.facets);
  add_count(m,"dropped_nonfinite",(long)geom_snap.dropped);
  cJSON_AddBoolToObject(m,"truncated",(geom_snap.flags&GEOM_F_TRUNCATED)?1:0);
  /* D-301: present only when vertices were merged to fit the ceiling. */
  if(geom_snap.flags&GEOM_F_SIMPLIFIED) {
    cJSON *detail=cJSON_AddObjectToObject(m,"simplified"),*planes;
    int i,k;
    add_count(detail,"source_facet_count",(long)geom_snap.source_facets);
    add_count(detail,"source_edge_count",(long)geom_snap.source_edges);
    cJSON_AddBoolToObject(detail,"region_exact",geom_snap.region_exact);
    planes=cJSON_AddArrayToObject(detail,"region");
    for(i=0;i<geom_region_count;i++) {
      cJSON *row=cJSON_CreateArray();
      for(k=0;k<4;k++) {
        char text[64];
        bridge_real_text((REAL)geom_region[i][k],text,sizeof(text));
        cJSON_AddItemToArray(row,cJSON_CreateString(text));
      }
      cJSON_AddItemToArray(planes,row);
    }
  }
  {
    cJSON *preview=cJSON_AddObjectToObject(m,"constraint_preview");
    cJSON *catalog=cJSON_AddArrayToObject(preview,"catalog");
    int i,listed=0;
    cJSON_AddBoolToObject(preview,"supported",convis_supported());
    cJSON_AddBoolToObject(preview,"enabled",geom_snap.constraint_preview);
    cJSON_AddStringToObject(preview,"reason",convis_supported()?"":convis_reason());
    for(i=0;i<web.maxcon && listed<32;i++) {
      struct constraint *con=get_constraint(i);cJSON *entry;
      if(!(con->attr&IN_USE))continue;
      entry=cJSON_CreateObject();add_count(entry,"number",i);
      if(con->attr&NAMED_THING)cJSON_AddStringToObject(entry,"name",con->name);
      cJSON_AddStringToObject(entry,"sense",con->attr&NONPOSITIVE?"nonpositive":con->attr&NONNEGATIVE?"nonnegative":"equality");
      cJSON_AddBoolToObject(entry,"drawable",convis_drawable(i));
      cJSON_AddItemToArray(catalog,entry);listed++;
    }
    for(;i<web.maxcon;i++)if(get_constraint(i)->attr&IN_USE)break;
    cJSON_AddBoolToObject(preview,"catalog_truncated",i<web.maxcon);
    {
      int selected[CONVIS_MAX_SURFACES],clip,resolution;
      int known=convis_config(selected,&clip,&resolution);
      if(geom_snap.constraint_preview) {
        memcpy(selected,convis.selected,sizeof(selected));
        clip=convis.clip_constraint==-2?-1:convis.clip_constraint+1;known=1;
      }
      if(known) {
        cJSON *selection=cJSON_AddArrayToObject(preview,"selection");
        for(i=0;i<CONVIS_MAX_SURFACES;i++)if(selected[i]>0) {
          char text[32];snprintf(text,sizeof(text),"%d",selected[i]-1);
          cJSON_AddItemToArray(selection,cJSON_CreateString(text));
        }
        if(clip<0)cJSON_AddStringToObject(preview,"clip","-1");else add_count(preview,"clip",clip);
        if(!geom_snap.constraint_preview)add_count(preview,"resolution",resolution);
      }
    }
    if(geom_snap.constraint_preview) {
      cJSON *bounds=cJSON_AddArrayToObject(preview,"bounds");
      cJSON *guards=cJSON_AddArrayToObject(preview,"clipped_by");
      cJSON *same=cJSON_AddArrayToObject(preview,"coincident");
      cJSON_AddBoolToObject(preview,"automatic",convis.automatic);
      for(i=0;i<convis.guard_count;i++) {
        char text[32];snprintf(text,sizeof(text),"%d",convis.guards[i]);
        cJSON_AddItemToArray(guards,cJSON_CreateString(text));
      }
      for(i=0;i<convis.coincident_count;i++) {
        cJSON *pair=cJSON_CreateObject();
        add_count(pair,"number",convis.coincident[i][0]);
        add_count(pair,"drawn_as",convis.coincident[i][1]);
        cJSON_AddItemToArray(same,pair);
      }
      add_count(preview,"resolution",convis.resolution);
      add_count(preview,"requested_resolution",convis.requested);
      add_count(preview,"builds",convis.builds);
      add_count(preview,"triangle_count",geom_snap.constraint_facets);
      add_count(preview,"dropped_nonfinite",convis.dropped);
      cJSON_AddBoolToObject(preview,"truncated",convis.truncated || (geom_snap.flags&GEOM_F_TRUNCATED));
      for(i=0;i<3;i++) {
        char low[64],high[64];bridge_real_text((REAL)convis.low[i],low,sizeof(low));bridge_real_text((REAL)convis.high[i],high,sizeof(high));
        cJSON_AddItemToArray(bounds,cJSON_CreateString(low));cJSON_AddItemToArray(bounds,cJSON_CreateString(high));
      }
    }
  }
  /* The interactive camera graphgen did *not* apply (phase 09, D-029).  The
     GUI is the device backend here, so it needs the same view_matrix[][] the
     screen backend would multiply by; publishing it beside the primitives is
     what makes a typed view command and a pointer drag the same operation.
     It is display state, not authoritative geometry, but it is written in the
     same round-trippable decimal form so the GUI can send it straight back. */
  add_count(m,"view_dimension",(long)geom_snap.view_dimension);
  { cJSON *rows=cJSON_AddArrayToObject(m,"view_matrix"); int i,k;
    for(i=0;i<geom_snap.view_dimension;i++) {
      cJSON *row=cJSON_CreateArray();
      for(k=0;k<geom_snap.view_dimension;k++) {
        char text[64];
        bridge_real_text(geom_snap.view_matrix[i][k],text,sizeof(text));
        cJSON_AddItemToArray(row,cJSON_CreateString(text));
      }
      cJSON_AddItemToArray(rows,row);
    }
  }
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
/* Send the current complete capture as one geometry transaction.  The final
   frame at a boundary consumes the capture.  A provisional frame (D-204)
   leaves it in place, so the boundary still publishes the same surface as the
   final frame of the execution. */
static void send_geometry_locked(int provisional)
{
  cJSON *j,*p; size_t offset; unsigned index,count; uint64_t snapshot;
  if(!geom_snap.complete || !geom_snap.size || geom_snap.size>geom_snapshot_limit()) {
    if(!provisional) geom_snapshot_discard();
    return;
  }
  count=(unsigned)((geom_snap.size+EVG_CHUNK_MAX-1)/EVG_CHUNK_MAX);
  if(!count || count>geom_snapshot_limit()/EVG_CHUNK_MAX) {
    if(!provisional) geom_snapshot_discard();
    return;
  }
  bridge.geometry++; snapshot=++bridge.snapshot;
  j=event_locked("geometry_begin",0);
  geometry_envelope(j,snapshot);
  p=body(j);
  add_count(p,"chunk_count",(long)count);
  add_count(p,"byte_count",(long)geom_snap.size);
  cJSON_AddStringToObject(p,"encoding",geom_snap.constraint_preview?GEOM_CONSTRAINT_ENCODING:GEOM_ENCODING);
  if(provisional) {
    cJSON *g;
    cJSON_AddBoolToObject(p,"provisional",1);
    /* D-259: where the running execution is.  The energy and scale are the
       globals iterate() last stored, the same numbers its console line
       prints; they are provisional like the frame, and the state route
       stays the authority at the boundary. */
    g=cJSON_AddObjectToObject(p,"progress");
    add_real(g,"energy",web.total_energy);
    add_real(g,"scale",web.scale);
    if(repeat_depth>0) {
      REAL fraction=0,share=1;
      int i;
      for(i=0;i<repeat_depth;i++) {
        if(repeat_nest[i].count<=0) break;
        share/=(REAL)repeat_nest[i].count;
        fraction+=share*(REAL)repeat_nest[i].done;
      }
      if(fraction>1) fraction=1;
      add_count(g,"loop",repeat_loops);
      add_count(g,"done",repeat_nest[0].done);
      add_count(g,"count",repeat_nest[0].count);
      add_count(g,"depth",(long)repeat_depth);
      add_real(g,"fraction",fraction);
    }
  }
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
  if(!provisional) geom_snapshot_discard();
}
static void publish_geometry_locked(void)
{
  send_geometry_locked(0);
}
/* Live geometry (D-204).  While an execution runs, the newest complete
   capture goes out as a provisional frame at most every BRIDGE_LIVE_MS.  A
   capture is complete only after graphgen() returned at a display() call,
   where the surface is between operations, so it is as coherent as the
   capture the boundary itself publishes.  The frame keeps the current
   state_revision, which does not move until the execution finishes, and
   carries "provisional":true; the authoritative state and the final frame
   still come only at the owner boundary.  A frame is sent only when the
   writer queue is empty, so frames coalesce instead of queueing behind a slow
   reader, and the owner then waits for most chunks to drain so the
   execution's own output always has room in the bounded queue.  A large
   frame (a constraint preview has tens of thousands of triangles) can take
   longer to send and drain than the solver step between two frames, so the
   gap also grows to BRIDGE_LIVE_COST times the last frame's cost: live frames
   then take at most about a fifth of the execution's time. */
#define BRIDGE_LIVE_COST 4
static void publish_live_locked(void)
{
  uint64_t gap=BRIDGE_LIVE_MS,start;
  if(!bridge.active || bridge.failed || bridge.closing || bridge.cancel_pending ||
      bridge.error || !geom_snap.complete || bridge.live_sent || bridge.count) return;
  if(BRIDGE_LIVE_COST*bridge.live_cost>gap) gap=BRIDGE_LIVE_COST*bridge.live_cost;
  if(now_ms()-bridge.live_ms<gap) return;
  start=now_ms();
  send_geometry_locked(1);
  bridge.live_sent=1;
  while(bridge.count>32 && !bridge.failed && !bridge.closing) WAIT();
  bridge.live_ms=now_ms(); bridge.live_cost=bridge.live_ms-start;
}
/* Called by the headless display() hook, on the interpreter owner, inside the
   ordinary graphgen() pipeline.  The final frame waits for the boundary; a
   running execution may also send the capture as a provisional live frame
   (D-204), which never replaces the boundary's final frame. */
void bridge_geometry(void)
{
  geom_snapshot_capture();
  LOCK(); bridge.live_sent=0; publish_live_locked(); UNLOCK();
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
/* Reads the optional `elements` object of a query_state (phase 12).  Returns 0
   when the object is there but asks for something this engine will not serve,
   so the caller refuses the request recoverably instead of failing the
   session.  A client that sends no `elements` gets exactly the phase-07
   answer. */
static int parse_element_query(cJSON *p)
{
  cJSON *els,*ids,*item;
  uint64_t number;
  int type;
  bridge.query_element_type=-1;
  bridge.query_offset=0; bridge.query_limit=0; bridge.query_id_count=0;
  els=cJSON_GetObjectItemCaseSensitive(p,"elements");
  if(!els) return 1;
  if(!cJSON_IsObject(els)) return 0;
  type=bridge_element_type(evg_string(els,"type"));
  if(type<0) return 0;
  ids=cJSON_GetObjectItemCaseSensitive(els,"ids");
  if(ids) {
    if(!cJSON_IsArray(ids)) return 0;
    if(cJSON_GetArraySize(ids)<1 ||
        cJSON_GetArraySize(ids)>BRIDGE_QUERY_IDS) return 0;
    for(item=ids->child;item;item=item->next) {
      if(!evg_uint(item,&number)) return 0;
      /* A value wider than this build's ID names no element.  Narrowing it
         would answer with another one. */
      if((uint64_t)(element_id)number!=number) return 0;
      bridge.query_ids[bridge.query_id_count++]=(element_id)number;
    }
  } else {
    if(cJSON_GetObjectItemCaseSensitive(els,"offset")) {
      if(!evg_uint(cJSON_GetObjectItemCaseSensitive(els,"offset"),&number) ||
          number>(uint64_t)0x7fffffff) return 0;
      bridge.query_offset=(unsigned)number;
    }
    bridge.query_limit=BRIDGE_PAGE_MAX;
    if(cJSON_GetObjectItemCaseSensitive(els,"limit")) {
      if(!evg_uint(cJSON_GetObjectItemCaseSensitive(els,"limit"),&number) ||
          number<1 || number>BRIDGE_PAGE_MAX) return 0;
      bridge.query_limit=(unsigned)number;
    }
  }
  bridge.query_element_type=type;
  return 1;
}
/* Reads the optional `geometry_region` of a query_state (D-301): up to six
   half spaces a.x <= b as decimal strings, or none for the whole model.
   Returns 0 when it is there but cannot be served. */
static int parse_region_query(cJSON *p)
{
  cJSON *region,*planes,*row,*item;
  int i=0,k;
  bridge.query_region=-1;
  region=cJSON_GetObjectItemCaseSensitive(p,"geometry_region");
  if(!region) return 1;
  planes=cJSON_GetObjectItemCaseSensitive(region,"planes");
  if(!cJSON_IsArray(planes) || cJSON_GetArraySize(planes)>GEOM_REGION_PLANES)
    return 0;
  for(row=planes->child;row;row=row->next,i++) {
    if(!cJSON_IsArray(row) || cJSON_GetArraySize(row)!=4) return 0;
    for(k=0,item=row->child;k<4;k++,item=item->next) {
      char *end; double value;
      if(!cJSON_IsString(item) || !item->valuestring[0]) return 0;
      value=strtod(item->valuestring,&end);
      if(*end || value!=value || value-value!=0) return 0;
      bridge.query_planes[i][k]=value;
    }
  }
  bridge.query_region=i;
  return 1;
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
      else if(cJSON_GetObjectItemCaseSensitive(p,"detail_profile") &&
          (!evg_string(p,"detail_profile") ||
           strcmp(evg_string(p,"detail_profile"),"numerical") ||
           cJSON_GetObjectItemCaseSensitive(p,"elements")))
        refuse_locked("query_state_detail_profile_unsupported");
      else if(!parse_element_query(p))
        refuse_locked("query_state_element_request_unsupported");
      else if(!parse_region_query(p))
        refuse_locked("query_state_geometry_region_unsupported");
      else {
        bridge.request=bridge.query_request=r;
        bridge.query_numerical=cJSON_GetObjectItemCaseSensitive(p,"detail_profile")!=NULL;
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
  int no_delay=1;
  int option_index;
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
  /* D-151: control frames have separate header/payload writes. Do not hold
     the payload waiting for an acknowledgement of a small header packet. */
  if(setsockopt(bridge.socket,IPPROTO_TCP,TCP_NODELAY,
               (const char *)&no_delay,sizeof(no_delay))) exit(2);
  memset(&address,0,sizeof(address)); address.sin_family=AF_INET;
  address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  address.sin_port=htons((unsigned short)atoi((*argv)[2]));
  setsockopt(bridge.socket,SOL_SOCKET,SO_SNDTIMEO,(const char *)&timeout,sizeof(timeout));
  if(connect(bridge.socket,(struct sockaddr *)&address,sizeof(address))) exit(2);
  /* Remove only bridge arguments; retain legacy options/datafile order. */
  memmove(*argv+1,*argv+4,(size_t)(*argc-3)*sizeof(char *)); *argc-=3;
  for(option_index=1;option_index<*argc;)
  {
    int sandbox=!strcmp((*argv)[option_index],"--sandbox");
    if(sandbox || !strcmp((*argv)[option_index],"--data-only"))
    {
      if(sandbox) bridge_sandbox_on=1;
      else bridge_data_only_on=1;
      memmove(*argv+option_index,*argv+option_index+1,
        (size_t)(*argc-option_index)*sizeof(char *));
      --*argc;
    }
    else ++option_index;
  }
#ifdef WIN32
  receiver_handle=CreateThread(NULL,0,receiver,NULL,0,NULL);
  writer_handle=CreateThread(NULL,0,writer,NULL,0,NULL);
  if(!receiver_handle || !writer_handle) exit(2);
#else
  if(pthread_create(&receiver_handle,NULL,receiver,NULL) ||
      pthread_create(&writer_handle,NULL,writer,NULL)) exit(2);
#endif
  /* A client that goes away closes the socket, which sets failed.  This limit
     is for a silent one; on a loaded PC either side can stand still for many
     seconds, so a finished handshake counts however late it is. */
  deadline=now_ms()+60000;
  for(;;) {
    int done,failed; LOCK(); done=bridge.negotiated; failed=bridge.failed; UNLOCK();
    if(failed) exit(3);
    if(done) break;
    if(now_ms()>deadline) exit(3);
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
  cJSON_AddStringToObject(p,"build","Surface Evolver 2.70a real bridge");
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
  convis_reset();
  geom_region_set(0,NULL);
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
  if(mode!=WARNING)convis_error_cleanup();
  cJSON *j; char number_text[32]; const char *source=0,*kind="input";
  LOCK(); if(mode!=WARNING) bridge.error=1;
  j=event_locked("diagnostic",1); snprintf(number_text,sizeof(number_text),"%d",code);
  cJSON_AddStringToObject(body(j),"severity",mode==WARNING?"warning":"error");
  cJSON_AddStringToObject(body(j),"code",number_text);
  /* Capture the interpreter's source stack before kb_error() unwinds it.
     This is metadata from the parser that raised the error, not a second
     parser or a reconstruction from transcript text. */
  if(datafile_flag && include_depth>0) {
    source=datafile_stack[include_depth-1].filename; kind="datafile";
  } else if(read_depth>0) {
    source=cmdfile_stack[read_depth-1].filename; kind="command_file";
  } else if(file_no>0 && file_no<file_no_used && file_names[file_no]) {
    source=file_names[file_no]; kind="command_file";
  } else if(datafile_flag && datafilename[0]) {
    source=datafilename; kind="datafile";
  }
  if(source && source[0]) cJSON_AddStringToObject(body(j),"source_file",source);
  if(line_no>0) add_count(body(j),"line",(long)line_no);
  cJSON_AddStringToObject(body(j),"source_kind",kind);
  /* Legacy message buffers are bounded well below one control frame. */
  cJSON_AddStringToObject(body(j),"text",text); emit_locked(j); UNLOCK();
}
/* Called only by the interpreter owner between complete iterations. The
   receiver only writes the mailbox; no C state or recovery path crosses it.
   Returns 0, or the break level the caller sets: BREAKREPEAT ends the
   repetition of a typed command (D-024, D-046); while a `read` command file
   is executing, BREAKFULL takes the legacy interrupt route (catcher() in
   utility.c): error 2073 at the next node aborts the command and, as any
   recoverable error does, the rest of the command files (D-076). */
int bridge_cancel_point(void)
{
  int observed=0; cJSON *j;
  LOCK();
  if(bridge.active && bridge.cancel_pending) {
    bridge.cancel_pending=0; bridge.cancelled=1;
    observed=(read_depth>0 && cmdfile_stack[read_depth-1].fd!=stdin)?
      BREAKFULL:BREAKREPEAT;
    j=event_locked("cancel_ack",1);
    cJSON_AddStringToObject(body(j),"status","observed"); emit_locked(j);
  }
  /* A capture the rate limit held back goes out here, between iterations. */
  if(!observed) publish_live_locked();
  UNLOCK();
  return observed;
}
/* Whether the current execution has observed a Stop (owner thread only). */
int bridge_cancelled(void)
{
  int c;
  LOCK(); c=bridge.active && bridge.cancelled; UNLOCK();
  return c;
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
    bridge.query_numerical=0;
    bridge.query_element_type=-1; bridge.query_id_count=0;
    /* D-301: the state answer goes first, then the same surface again with
       the detail where the client looks.  The capture runs unlocked, as it
       does for display(); input that arrives meanwhile waits its turn. */
    if(bridge.query_region>=0) {
      int old_iterate_flag=iterate_flag;
      geom_region_set(bridge.query_region,bridge.query_planes);
      bridge.query_region=-1;
      UNLOCK(); geom_snapshot_capture(); LOCK();
      iterate_flag=old_iterate_flag;
      if(!bridge.failed && !bridge.shutdown) publish_geometry_locked();
    }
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
/* `chdir` takes a UTF-8 name under the bridge, like bridge_fopen (21ae). */
int bridge_chdir(const char *name)
{
  wchar_t *wide_name;
  int result=-1;
  int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,NULL,0);
  if(!n) return -1;
  wide_name=malloc((size_t)n*sizeof(wchar_t));
  if(!wide_name) return -1;
  if(MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,name,-1,wide_name,n))
    result=_wchdir(wide_name);
  free(wide_name); return result;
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
