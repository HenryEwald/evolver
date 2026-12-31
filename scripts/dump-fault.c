/* Fault injection for scripts/dump-check.py; never part of a product build.
   The check links this file with the CLI objects and GNU ld --wrap, and sets
   DUMP_FAULT to write:N (the file goes bad at the Nth fputs), block:N (at the
   Nth fwrite, which writes the elements), flush:N (the Nth flush fails), sync,
   close or rename. Each fault happens once, on the first file written. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

static FILE *watched; /* first ordinary file written */
static int pieces, blocks, flushes, done;

static int fault(const char *kind)
{ const char *want = getenv("DUMP_FAULT");
  return want && !done && strncmp(want,kind,strlen(kind)) == 0;
}

int __real_fputs(const char *,FILE *);
int __wrap_fputs(const char *s,FILE *f)
{ if ( f != stdout && f != stderr )
  { if ( !watched ) watched = f;
    if ( f == watched )
    { /* a genuine I/O error: the descriptor vanishes under the stream */
      if ( fault("write:") && ++pieces >= atoi(getenv("DUMP_FAULT")+6) )
      { done = 1; close(fileno(f)); }
    }
  }
  return __real_fputs(s,f);
}

size_t __real_fwrite(const void *,size_t,size_t,FILE *);
size_t __wrap_fwrite(const void *s,size_t size,size_t n,FILE *f)
{ if ( f == watched && f && fault("block:") && ++blocks >= atoi(getenv("DUMP_FAULT")+6) )
  { done = 1; close(fileno(f)); }
  return __real_fwrite(s,size,n,f);
}

int __real_fflush(FILE *);
int __wrap_fflush(FILE *f)
{ if ( f && f == watched && fault("flush:") && ++flushes >= atoi(getenv("DUMP_FAULT")+6) )
  { done = 1; errno = ENOSPC; return EOF; }
  return __real_fflush(f);
}

int __real_fclose(FILE *);
int __wrap_fclose(FILE *f)
{ int ours = (f == watched && watched != NULL);
  int result = __real_fclose(f);
  if ( ours )
  { watched = NULL;
    if ( fault("close") ) { done = 1; errno = ENOSPC; return EOF; }
  }
  return result;
}

#ifdef _WIN32
extern int (*__real___imp__commit)(int);
extern BOOL (WINAPI *__real___imp_MoveFileExW)(LPCWSTR,LPCWSTR,DWORD);
#define SYNC __real___imp__commit
#else
int __real_fsync(int);
#define SYNC __real_fsync
#endif
static int bad_sync(int fd)
{ if ( fault("sync") ) { done = 1; errno = ENOSPC; return -1; }
  return SYNC(fd);
}
#ifdef _WIN32
static BOOL WINAPI bad_move(LPCWSTR a,LPCWSTR b,DWORD flags)
{ if ( fault("rename") ) { done = 1; SetLastError(ERROR_DISK_FULL); return FALSE; }
  return __real___imp_MoveFileExW(a,b,flags);
}
int (*__wrap___imp__commit)(int) = bad_sync;
BOOL (WINAPI *__wrap___imp_MoveFileExW)(LPCWSTR,LPCWSTR,DWORD) = bad_move;
#else
int __wrap_fsync(int fd) { return bad_sync(fd); }
int __real_rename(const char *,const char *);
int __wrap_rename(const char *a,const char *b)
{ if ( fault("rename") ) { done = 1; errno = ENOSPC; return -1; }
  return __real_rename(a,b);
}
#endif
