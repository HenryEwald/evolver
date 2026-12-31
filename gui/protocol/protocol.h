#ifndef EVOLVER_GUI_PROTOCOL_H
#define EVOLVER_GUI_PROTOCOL_H
#include <stddef.h>
#include <stdint.h>
#include "vendor/cJSON.h"

#define EVG_HEADER 12u
#define EVG_CONTROL_MAX 65536u
#define EVG_CHUNK_MAX 65536u
#define EVG_GEOMETRY_MAX (16u*1024u*1024u)
#define EVG_CHUNKS_MAX 256u
/* D-300: a client may start the engine with EVOLVER_GEOMETRY_MIB up to this
   many MiB (16 chunks each). Without it the v1 ceiling above applies. */
#define EVG_GEOMETRY_MIB_MAX 128u
#define EVG_CHUNKS_PER_MIB 16u
#define EVG_INPUT_MAX (1024u*1024u)
#define EVG_TEXT_MAX 16384u
#define EVG_INPUT_CHUNKS 64u

/* Callback owns neither bytes nor JSON; copy before returning if needed.
   Failure is terminal: never search for magic inside a damaged frame. */
typedef int (*evg_frame_fn)(void *, unsigned, const unsigned char *, size_t);
typedef struct {
  unsigned char header[EVG_HEADER];
  unsigned char *body;
  size_t have, length, used;
  unsigned kind;
  uint64_t deadline_ms;
  int failed;
} evg_decoder;
void evg_decoder_init(evg_decoder *);
void evg_decoder_free(evg_decoder *);
int evg_feed(evg_decoder *, const void *, size_t, evg_frame_fn, void *);
int evg_eof(evg_decoder *);
/* Caller supplies monotonic milliseconds before/after reads and on timer ticks. */
int evg_tick(evg_decoder *, uint64_t);
void evg_header(unsigned char *, unsigned, uint32_t);
int evg_uint(const cJSON *, uint64_t *);
const char *evg_string(const cJSON *, const char *);
cJSON *evg_parse(const unsigned char *, size_t);
cJSON *evg_message(const char *, const char *, uint64_t);
void evg_add_uint(cJSON *, const char *, uint64_t);
#endif
