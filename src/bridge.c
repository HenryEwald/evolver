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
  int negotiated,failed,shutdown,closing,active,error,ready,pending,assembling,model_initialized;
  int cancel_pending,cancelled;
  const char *boundary,*context;
  char input[EVG_INPUT_MAX+1];
  size_t size,position;
  unsigned index;
  uint64_t input_deadline;
  char *queue[128];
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
static int number(const cJSON *j,const char *key,uint64_t *n)
{ return evg_uint(cJSON_GetObjectItemCaseSensitive(j,key),n); }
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
    char *s; size_t n; unsigned char h[EVG_HEADER]; int ok;
    LOCK();
    while(!bridge.count && !bridge.failed && !bridge.closing) WAIT();
    if(bridge.failed || (!bridge.count && bridge.closing)) { UNLOCK(); break; }
    s=bridge.queue[bridge.head]; bridge.head=(bridge.head+1)%128;
    bridge.count--; n=strlen(s); bridge.queued_bytes-=n;
    UNLOCK();
    evg_header(h,1,(uint32_t)n);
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
  cJSON_AddItemToObject(p,"features",cJSON_CreateArray());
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
  bridge.generation++; bridge.revision=0;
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
  while(!bridge.pending && !bridge.cancel_pending &&
      !bridge.failed && !bridge.shutdown) WAIT();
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
