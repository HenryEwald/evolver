/* Transport fixture only. Scenarios are selected at launch; input text is
   echoed, never parsed or executed. No Evolver globals or numerical code. */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#ifdef _WIN32
#define _WIN32_WINNT 0x0600
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
#define CLOSE closesocket
#else
#include <sys/socket.h>
#include <sys/time.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <signal.h>
#include <time.h>
typedef int socket_t;
#define CLOSE close
#endif
#include "protocol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
  socket_t socket;
  const char *session, *scenario;
  uint64_t receive_seq, send_seq, request, execution, prompt, generation;
  int negotiated, running, waiting, stopping, assembling;
  size_t input_size;
  unsigned input_index;
  uint64_t input_deadline;
  char input[EVG_INPUT_MAX+1];
} fixture;
static uint64_t milliseconds(void)
{
#ifdef _WIN32
  return (uint64_t)GetTickCount64();
#else
  struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t);
  return (uint64_t)t.tv_sec*1000+(uint64_t)t.tv_nsec/1000000;
#endif
}
static int send_all(socket_t socket,const void *bytes,size_t n)
{
  const char *p=(const char *)bytes;
  while(n) {
    int k=send(socket,p,(int)n,0); if(k<=0) return 0;
    p+=k; n-=(size_t)k;
  }
  return 1;
}
static int emit(fixture *f,cJSON *j)
{
  unsigned char h[EVG_HEADER]; int ok=0;
  char *s=cJSON_PrintUnformatted(j);
  if(s && strlen(s)<=EVG_CONTROL_MAX) {
    evg_header(h,1,(uint32_t)strlen(s));
    /* Deliberately fragment every engine frame, including UTF-8 bytes. */
    ok=send_all(f->socket,h,3) && send_all(f->socket,h+3,9);
    if(ok) {
      size_t n=strlen(s),i;
      for(i=0;i<n && ok;i+=7) ok=send_all(f->socket,s+i,n-i<7?n-i:7);
    }
  }
  cJSON_free(s); cJSON_Delete(j); return ok;
}
static cJSON *event(fixture *f,const char *type)
{
  cJSON *j=evg_message(type,f->session,++f->send_seq);
  if(strcmp(type,"capabilities") && strcmp(type,"shutdown_ack") &&
      strcmp(type,"protocol_error")) {
    evg_add_uint(j,"request_id",f->request);
    evg_add_uint(j,"execution_id",f->execution);
    evg_add_uint(j,"model_generation",f->generation);
  }
  return j;
}
static int reject(fixture *f,const char *code)
{
  cJSON *j=event(f,"protocol_error");
  cJSON *p=cJSON_GetObjectItemCaseSensitive(j,"payload");
  cJSON_AddStringToObject(p,"code",code);
  cJSON_AddBoolToObject(p,"fatal",1);
  emit(f,j); return 0;
}
static int finish(fixture *f,const char *outcome)
{
  cJSON *j=event(f,"command_finished");
  cJSON *p=cJSON_GetObjectItemCaseSensitive(j,"payload");
  cJSON_AddStringToObject(p,"outcome",outcome);
  cJSON_AddStringToObject(p,"boundary","READY_MAIN");
  if(f->input_size<=EVG_TEXT_MAX) cJSON_AddStringToObject(p,"text",f->input);
  evg_add_uint(j,"state_revision",f->execution);
  f->running=f->waiting=f->assembling=0; f->input_size=0;
  return emit(f,j);
}
static int id(const cJSON *j,const char *key,uint64_t *v)
{ return evg_uint(cJSON_GetObjectItemCaseSensitive(j,key),v); }
static int receive(void *ctx,unsigned kind,const unsigned char *bytes,size_t n)
{
  fixture *f=(fixture *)ctx;
  cJSON *j,*p; const char *type,*text,*context;
  uint64_t seq,request,generation,execution,index; int ok=0;
  if(kind!=1 || !(j=evg_parse(bytes,n))) return reject(f,"invalid_envelope");
  type=evg_string(j,"message_type"); p=cJSON_GetObjectItemCaseSensitive(j,"payload");
  id(j,"sequence",&seq);
  if(strcmp(evg_string(j,"session_id"),f->session) || seq!=f->receive_seq+1)
    { cJSON_Delete(j); return reject(f,"stale_session_or_sequence"); }
  f->receive_seq=seq;
  if(f->assembling && milliseconds()>=f->input_deadline)
    { cJSON_Delete(j); return reject(f,"input_timeout"); }
  if(!f->negotiated) {
    const char *role=evg_string(p,"role");
    const cJSON *versions=cJSON_GetObjectItemCaseSensitive(p,"versions");
    if(strcmp(type,"hello") || !role || strcmp(role,"client") ||
        !cJSON_IsArray(versions) || cJSON_GetArraySize(versions)!=1 ||
        !cJSON_IsNumber(cJSON_GetArrayItem(versions,0)) ||
        cJSON_GetArrayItem(versions,0)->valuedouble!=1)
      { cJSON_Delete(j); return reject(f,"version_mismatch"); }
    f->negotiated=1;
    {
      cJSON *reply=event(f,"capabilities");
      cJSON *body=cJSON_GetObjectItemCaseSensitive(reply,"payload");
      cJSON_AddNumberToObject(body,"selected_version",1);
      cJSON_AddStringToObject(body,"role","mock_engine");
      cJSON_AddStringToObject(body,"state","READY_MAIN");
      cJSON_AddStringToObject(body,"build","phase04-fixture");
      cJSON_AddItemToObject(body,"features",cJSON_CreateArray());
      ok=emit(f,reply);
    }
  } else if(!strcmp(type,"shutdown")) {
    ok=emit(f,event(f,"shutdown_ack")); f->stopping=1;
  } else if(!strcmp(type,"submit_input")) {
    const cJSON *final=cJSON_GetObjectItemCaseSensitive(p,"final");
    text=evg_string(p,"text"); context=evg_string(p,"input_context");
    if(f->running || !id(j,"request_id",&request) || !request ||
       !id(j,"model_generation",&generation) || generation!=f->generation ||
       !id(p,"chunk_index",&index) || index!=f->input_index || index>=EVG_INPUT_CHUNKS ||
       !text || strlen(text)>EVG_TEXT_MAX || !context || strcmp(context,"main") ||
       !cJSON_IsBool(final) || (!cJSON_IsTrue(final) && (!text[0] || index==EVG_INPUT_CHUNKS-1)) ||
       f->input_size+strlen(text)>EVG_INPUT_MAX ||
       (!f->assembling && request<=f->request) ||
       (f->assembling && request!=f->request))
      { cJSON_Delete(j); return reject(f,"invalid_input_or_busy"); }
    if(!f->assembling) f->input_deadline=milliseconds()+10000;
    f->request=request; f->assembling=1;
    memcpy(f->input+f->input_size,text,strlen(text)+1);
    f->input_size+=strlen(text); f->input_index++;
    if(cJSON_IsTrue(final)) {
      cJSON *started; f->assembling=0; f->input_index=0; f->running=1;
      f->execution++; started=event(f,"command_started");
      cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(started,"payload"),
                              "state","RUNNING");
      ok=emit(f,started);
      if(ok && !strcmp(f->scenario,"prompt")) {
        cJSON *needed=event(f,"input_needed");
        cJSON *body=cJSON_GetObjectItemCaseSensitive(needed,"payload");
        f->prompt++; f->waiting=1; evg_add_uint(needed,"prompt_id",f->prompt);
        cJSON_AddStringToObject(body,"input_context","value");
        cJSON_AddStringToObject(body,"state","WAITING_PROMPT");
        cJSON_AddStringToObject(body,"text","Fixture value?");
        ok=emit(f,needed);
      } else if(ok && strcmp(f->scenario,"hold")) {
        if(!strcmp(f->scenario,"transcript")) {
          unsigned i;
          /* More than a pipe buffer on each stream: client must drain both. */
          for(i=0;i<4096;i++) {
            fputs("stdout EVG1 {not control} Unicode transcript\n",stdout);
            fputs("stderr EVG1 {not control} diagnostic\n",stderr);
          }
          fflush(stdout); fflush(stderr);
        }
        ok=finish(f,"ok");
      }
    } else ok=1;
  } else if(!strcmp(type,"prompt_reply")) {
    uint64_t prompt;
    text=evg_string(p,"text"); context=evg_string(p,"input_context");
    if(!f->waiting || !id(j,"prompt_id",&prompt) || prompt!=f->prompt ||
       !id(j,"request_id",&request) || request!=f->request ||
       !id(j,"execution_id",&execution) || execution!=f->execution ||
       !id(j,"model_generation",&generation) || generation!=f->generation ||
       !text || strlen(text)>EVG_TEXT_MAX || !context || strcmp(context,"value"))
      { cJSON_Delete(j); return reject(f,"stale_prompt"); }
    strcpy(f->input,text); ok=finish(f,"ok");
  } else if(!strcmp(type,"cancel_request")) {
    if(!f->running || !id(j,"request_id",&request) || request!=f->request ||
       !id(j,"execution_id",&execution) || execution!=f->execution ||
       !id(j,"model_generation",&generation) || generation!=f->generation)
      { cJSON_Delete(j); return reject(f,"stale_cancel"); }
    /* Fixture safe point. Real adapter must use an atomic mailbox outside
       the interpreter queue, and acknowledge only after owner observes it. */
    {
      cJSON *ack=event(f,"cancel_ack");
      cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(ack,"payload"),
                              "status","observed");
      ok=emit(f,ack) && finish(f,"cancelled");
    }
  } else { cJSON_Delete(j); return reject(f,"unknown_or_wrong_direction"); }
  cJSON_Delete(j); return ok;
}
int main(int argc,char **argv)
{
  struct sockaddr_in address; fixture *f; evg_decoder d;
  unsigned char bytes[4096]; int k,valid=1;
#ifdef _WIN32
  WSADATA wsa; DWORD timeout=2000;
  if(WSAStartup(MAKEWORD(2,2),&wsa)) return 2;
#else
  struct timeval timeout={2,0}; signal(SIGPIPE,SIG_IGN);
#endif
  if(argc!=4) return 2;
  f=(fixture *)calloc(1,sizeof(*f)); if(!f) return 2;
  f->session=argv[2]; f->scenario=argv[3]; f->generation=1;
  f->socket=socket(AF_INET,SOCK_STREAM,0);
  memset(&address,0,sizeof(address)); address.sin_family=AF_INET;
  address.sin_port=htons((unsigned short)atoi(argv[1]));
  address.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
  setsockopt(f->socket,SOL_SOCKET,SO_RCVTIMEO,(const char *)&timeout,sizeof(timeout));
  setsockopt(f->socket,SOL_SOCKET,SO_SNDTIMEO,(const char *)&timeout,sizeof(timeout));
  if(connect(f->socket,(struct sockaddr *)&address,sizeof(address))) { free(f); return 2; }
  evg_decoder_init(&d);
  while(!f->stopping && (k=recv(f->socket,(char *)bytes,sizeof(bytes),0))>0) {
    if(!evg_tick(&d,milliseconds()) ||
       !evg_feed(&d,bytes,(size_t)k,receive,f) || !evg_tick(&d,milliseconds()))
      { valid=0; break; }
  }
  if(!f->stopping && k<0) valid=0;
  if(!evg_eof(&d)) valid=0;
  CLOSE(f->socket); free(f);
#ifdef _WIN32
  WSACleanup();
#endif
  return valid?0:3;
}
