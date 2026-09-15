/* Direct tests of the shared C decoder, including the engine-to-client binary
   direction not accepted by the mock engine's incoming request handler. */
#include "protocol.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#define CHECK(x) do { if(!(x)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x); return 1; } } while(0)
typedef struct { const unsigned char *data; size_t size; unsigned calls; } expected;
static int accept(void *ctx,unsigned kind,const unsigned char *bytes,size_t n)
{
  expected *e=(expected *)ctx;
  if(kind!=2 || n!=e->size || memcmp(bytes,e->data,n)) return 0;
  e->calls++; return 1;
}
int main(void)
{
  evg_decoder d; expected e; unsigned char small[48],h[EVG_HEADER];
  unsigned char *wire; size_t offset,n=32+EVG_CHUNK_MAX; cJSON *j,*parsed;
  char *text; uint64_t id;
  memset(small+12,7,36); memcpy(small+44,"EVG1",4); evg_header(small,2,36);
  e.data=small+12; e.size=36;
  for(offset=0;offset<=sizeof(small);offset++) {
    evg_decoder_init(&d); e.calls=0;
    CHECK(evg_feed(&d,small,offset,accept,&e));
    CHECK(evg_feed(&d,small+offset,sizeof(small)-offset,accept,&e));
    CHECK(e.calls==1); CHECK(evg_eof(&d));
  }
  evg_decoder_init(&d); e.calls=0;
  CHECK(evg_feed(&d,small,sizeof(small),accept,&e));
  CHECK(evg_feed(&d,small,sizeof(small),accept,&e));
  CHECK(e.calls==2); CHECK(evg_eof(&d));
  for(offset=1;offset<sizeof(small);offset++) {
    evg_decoder_init(&d); e.calls=0;
    CHECK(evg_feed(&d,small,offset,accept,&e)); CHECK(!evg_eof(&d));
    CHECK(!evg_feed(&d,small,sizeof(small),accept,&e));
  }
  wire=(unsigned char *)malloc(n+EVG_HEADER); CHECK(wire);
  memset(wire+12,13,n); evg_header(wire,2,(uint32_t)n);
  e.data=wire+12; e.size=n; e.calls=0; evg_decoder_init(&d);
  for(offset=0;offset<n+12;offset+=997) {
    size_t take=n+12-offset; if(take>997) take=997;
    CHECK(evg_feed(&d,wire+offset,take,accept,&e));
  }
  CHECK(e.calls==1); CHECK(evg_eof(&d)); free(wire);
  evg_header(h,2,(uint32_t)n+1); evg_decoder_init(&d);
  CHECK(!evg_feed(&d,h,12,accept,&e)); CHECK(d.body==NULL);
  CHECK(!evg_feed(&d,small,sizeof(small),accept,&e));
  evg_decoder_init(&d); CHECK(evg_feed(&d,small,1,accept,&e));
  CHECK(evg_tick(&d,100)); CHECK(evg_tick(&d,5099)); CHECK(!evg_tick(&d,5100));
  CHECK(d.body==NULL); CHECK(!evg_eof(&d));
  j=evg_message("hello","0123456789abcdef0123456789abcdef",UINT64_MAX);
  cJSON_AddStringToObject(cJSON_GetObjectItemCaseSensitive(j,"payload"),"role","client");
  {
    cJSON *versions=cJSON_CreateArray();
    cJSON_AddItemToArray(versions,cJSON_CreateNumber(1));
    cJSON_AddItemToObject(cJSON_GetObjectItemCaseSensitive(j,"payload"),"versions",versions);
  }
  evg_add_uint(j,"request_id",UINT64_MAX);
  text=cJSON_PrintUnformatted(j); CHECK(text);
  parsed=evg_parse((unsigned char *)text,strlen(text)); CHECK(parsed);
  CHECK(evg_uint(cJSON_GetObjectItemCaseSensitive(parsed,"request_id"),&id));
  CHECK(id==UINT64_MAX); cJSON_Delete(parsed); cJSON_free(text); cJSON_Delete(j);
  puts("PASS C codec: binary all splits/coalescing/EOF, exact chunk bound, terminal failure, absolute deadline, uint64 encoding");
  return 0;
}
