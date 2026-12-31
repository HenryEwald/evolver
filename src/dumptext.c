/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: dumptext.c
*
*  Purpose: Text of dump files.  The functions in dump.c that describe an
*           element add to a struct dumptext instead of writing to a file,
*           so several threads can describe elements at the same time.
*           Nothing here writes a global after dumptext_init().
*
*  Numbers: real_text() gives the shortest text, of at least DPREC digits
*           before trailing zeros go, that atof() reads back as the same
*           number.  The usual sizes of numbers are done here with exact
*           integers; sprintf() does the rest, and gives the same text.
*/

#include "include.h"
#include <stdarg.h>

#if defined(__SIZEOF_INT128__) && !defined(LONGDOUBLE) && !defined(FLOAT128) \
      && !defined(FLOAT)
#define FAST_REALS
typedef unsigned __int128 wide_t;
#define FIVES 56             /* 5^55 is the last power below 2^128 */
#define MAXSHIFT 110         /* so that differences fit in a wide_t */
static wide_t fives[FIVES];
static int long_exponent;    /* whether sprintf() writes e-005 for e-05 */
static int short_real_fast;  /* whether %g is what short_real_text() expects */
#endif
static int text_ready;

/*****************************************************************
*
*  function: dumptext_init()
*
*  purpose:  Tables for the numbers.  Called in the main thread before others
*            use this file.
*/

void dumptext_init(void)
{
#ifdef FAST_REALS
  char buf[64];
  int i;
  if ( text_ready ) return;
  fives[0] = 1;
  for ( i = 1 ; i < FIVES ; i++ ) fives[i] = 5*fives[i-1];
  sprintf(buf,"%g",1e-5);
  long_exponent = (strcmp(buf,"1e-005") == 0);
  short_real_fast = long_exponent || (strcmp(buf,"1e-05") == 0);
#endif
  text_ready = 1;
} /* end dumptext_init() */

/*****************************************************************
*
*  function: dumptext_room()
*
*  purpose:  Make room for some more characters and a final zero.
*/

void dumptext_room(struct dumptext *t, size_t more)
{ size_t need = t->length + more + 1;
  char *s;

  if ( need <= t->alloc ) return;
  need += need/2 + 1000;
  s = realloc(t->s,need);
  if ( s == NULL )
    kb_error(8790,"Out of memory for the text of a dump.\n",RECOVERABLE);
  t->s = s;
  t->alloc = need;
} /* end dumptext_room() */

/*****************************************************************
*
*  functions: put_text(), put()
*
*  purpose:   Add a string, or what sprintf() would write.
*/

void put_text(struct dumptext *t, char *text)
{ size_t n = strlen(text);
  if ( t->length + n >= t->alloc ) dumptext_room(t,n);
  memcpy(t->s+t->length,text,n+1);
  t->length += n;
} /* end put_text() */

void put(struct dumptext *t, char *format, ...)
{ va_list args;
  int n;
  size_t space = 200;

  for (;;)
  { dumptext_room(t,space);
    va_start(args,format);
    n = vsnprintf(t->s+t->length,space,format,args);
    va_end(args);
    if ( (n >= 0) && ((size_t)n < space) ) break;
    space *= 4;
  }
  t->length += n;
} /* end put() */

/*****************************************************************
*
*  function: put_padded()
*
*  purpose:  Add n characters, with blanks before them up to a width.
*/

static void put_padded(struct dumptext *t, char *text, int n, int width)
{ int blanks = (width > n) ? width-n : 0;
  char *to;

  if ( t->length + blanks + n >= t->alloc ) dumptext_room(t,blanks+n);
  to = t->s + t->length;
  while ( blanks-- > 0 ) { *(to++) = ' '; t->length++; }
  memcpy(to,text,n);
  to[n] = 0;
  t->length += n;
} /* end put_padded() */

/*****************************************************************
*
*  function: put_id()
*
*  purpose:  Add the number of an element as ELNAME() writes it, or as
*            SELNAME() does if with_sign.
*/

void put_id(struct dumptext *t, element_id id, int width, int with_sign)
{ char buf[40];
  char *c = buf + sizeof(buf);
  int n;

  if ( !valid_id(id) ) { put_padded(t,"",0,width); return; }
#ifdef MPI_EVOLVER
  { char task[16];
    int k = sprintf(task,"@%d",id_task(id));
    c -= k; memcpy(c,task,k);
  }
#endif
  n = (int)(id & OFFSETMASK) + 1;
  do { *(--c) = (char)('0' + n%10); n /= 10; } while ( n );
  if ( with_sign && inverted(id) ) *(--c) = '-';
  put_padded(t,c,(int)(buf+sizeof(buf)-c),width);
} /* end put_id() */

#ifdef FAST_REALS

/* A positive number x as (whole + part/2^shift)*10^(point-16), with whole of
   17 digits.  Nothing is rounded. */
struct decimal
{ unsigned long long whole;
  wide_t part;
  int shift;
  int point;            /* power of ten of the first digit */
  wide_t ulp;           /* distance to the next REAL, in units of part */
  int gap_below_half;   /* whether the REAL below is only half as far away */
};

static unsigned long long tens[18] = { 1ull,10ull,100ull,1000ull,10000ull,
  100000ull,1000000ull,10000000ull,100000000ull,1000000000ull,10000000000ull,
  100000000000ull,1000000000000ull,10000000000000ull,100000000000000ull,
  1000000000000000ull,10000000000000000ull,100000000000000000ull };

/*****************************************************************
*
*  function: decimal_make()
*
*  return:   0 if x is not in the range done here
*/

static int decimal_make(double x, struct decimal *d)
{ unsigned long long bits,m,low;
  int e,k,tries;
  wide_t p0,p1;

  memcpy(&bits,&x,sizeof(bits));
  e = (int)(bits >> 52);   /* also the sign, which makes it too large */
  if ( e < 900 || e > 1085 ) return 0;
  m = (bits & ((1ull<<52)-1)) | (1ull<<52);
  e -= 1075;               /* x = m*2^e */
  d->gap_below_half = (m == (1ull<<52));
  /* log10(2) is 315653/2^20; the loop corrects a wrong guess */
  d->point = (int)((((long long)(e+52))*315653) >> 20);
  for ( tries = 0 ; tries < 3 ; tries++ )
  { k = 16 - d->point;
    if ( k < 0 || k >= FIVES ) return 0;
    d->shift = -(e+k);
    if ( d->shift < 1 || d->shift > MAXSHIFT ) return 0;
    p0 = (wide_t)m*(unsigned long long)fives[k];
    p1 = (wide_t)m*(unsigned long long)(fives[k]>>64) + (p0>>64);
    low = (unsigned long long)p0;
    if ( d->shift < 64 )
    { d->whole = (unsigned long long)((p1<<(64-d->shift)) | (low>>d->shift));
      d->part = low & ((1ull<<d->shift)-1);
    }
    else
    { d->whole = (unsigned long long)(p1>>(d->shift-64));
      d->part = ((p1 & (((wide_t)1<<(d->shift-64))-1))<<64) | low;
    }
    if ( d->whole < tens[16] ) d->point--;
    else if ( d->whole >= tens[17] ) d->point++;
    else { d->ulp = fives[k]; return 1; }
  }
  return 0;
} /* end decimal_make() */

/*****************************************************************
*
*  function: decimal_round()
*
*  purpose:  Round to a number of digits, as an integer of that many digits
*            (or one more, if all were 9).
*  return:   0 if exactly in the middle; sprintf() has its own rule for that
*/

static int decimal_round(struct decimal *d, int digits, unsigned long long *n)
{ unsigned long long unit = tens[17-digits];
  unsigned long long rest = d->whole % unit;
  wide_t half = (wide_t)1<<(d->shift-1);
  int up;

  *n = d->whole/unit;
  if ( unit == 1 )
  { if ( d->part == half ) return 0;
    up = d->part > half;
  }
  else
  { if ( (2*rest == unit) && (d->part == 0) ) return 0;
    up = 2*rest >= unit;
  }
  *n += up;
  return 1;
} /* end decimal_round() */

/*****************************************************************
*
*  function: decimal_same()
*
*  purpose:  Whether n, of this many digits, is nearer to the number of d than
*            to any other REAL.  Used for 15 digits and more only, so the
*            difference is small.
*  return:   1 yes, 0 no, -1 exactly between two
*/

static int decimal_same(struct decimal *d, int digits, unsigned long long n)
{ unsigned long long value = n*tens[17-digits];
  wide_t off;

  if ( value > d->whole )
    off = ((wide_t)(value-d->whole)<<d->shift) - d->part;
  else
  { off = ((wide_t)(d->whole-value)<<d->shift) + d->part;
    if ( d->gap_below_half ) off *= 2;
  }
  if ( 2*off == d->ulp ) return -1;
  return 2*off < d->ulp;
} /* end decimal_same() */

/*****************************************************************
*
*  function: decimal_write()
*
*  purpose:  Write as %.*g does.
*/

static int decimal_write(char *buf, int negative, unsigned long long n,
  int digits, int point)
{ char text[24];
  char *to = buf;
  int precision = digits;
  int i;

  if ( n == tens[digits] ) { n /= 10; point++; }
  for ( i = digits-1 ; i >= 0 ; i-- ) { text[i] = (char)('0'+n%10); n /= 10; }
  while ( digits > 1 && text[digits-1] == '0' ) digits--;

  if ( negative ) *(to++) = '-';
  if ( point < -4 || point >= precision )
  { int e = (point < 0) ? -point : point;
    *(to++) = text[0];
    if ( digits > 1 )
    { *(to++) = '.';
      memcpy(to,text+1,digits-1); to += digits-1;
    }
    *(to++) = 'e';
    *(to++) = (point < 0) ? '-' : '+';
    if ( long_exponent ) *(to++) = '0';   /* e is below 100 here */
    *(to++) = (char)('0'+e/10);
    *(to++) = (char)('0'+e%10);
  }
  else if ( point < 0 )
  { *(to++) = '0'; *(to++) = '.';
    for ( i = -1 ; i > point ; i-- ) *(to++) = '0';
    memcpy(to,text,digits); to += digits;
  }
  else
  { for ( i = 0 ; i <= point ; i++ ) *(to++) = (i < digits) ? text[i] : '0';
    if ( digits > point+1 )
    { *(to++) = '.';
      memcpy(to,text+point+1,digits-point-1); to += digits-point-1;
    }
  }
  *to = 0;
  return (int)(to-buf);
} /* end decimal_write() */
#endif

/*****************************************************************
*
*  function: real_text()
*
*  purpose:  Shortest decimal text that reads back as the same REAL, using the
*            same atof() as the datafile scanner.
*  input:    buf - room for 64 characters
*  return:   number of characters
*/

int real_text(char *buf, REAL value)
{ int prec;
  int n = 0;

  if ( !text_ready ) dumptext_init();
#ifdef FAST_REALS
  if ( (value == 0.0) && !signbit(value) ) { strcpy(buf,"0"); return 1; }
  if ( (DPREC >= 15) && (DPREC <= 17) && short_real_fast )
  { struct decimal d;
    unsigned long long digits;
    if ( decimal_make(fabs(value),&d) )
      for ( prec = DPREC ; prec <= 17 ; prec++ )
      { int same;
        if ( !decimal_round(&d,prec,&digits) ) break;
        same = decimal_same(&d,prec,digits);
        if ( same < 0 ) break;
        if ( same == 0 ) continue;
        n = decimal_write(buf,value < 0.0,digits,prec,d.point);
        /* an atof() that rounds in another way gets more digits below */
        if ( atof(buf) == value ) return n;
        break;
      }
  }
#endif
  for ( prec = DPREC ; prec <= DPREC+5 ; prec++ )
  { volatile REAL back; /* no extra register precision in the comparison */
#ifdef FLOAT128
    n = sprintf(buf,"%.*Qg",prec,value);
#elif defined(LONGDOUBLE)
    n = sprintf(buf,"%.*Lg",prec,value);
#else
    n = sprintf(buf,"%.*g",prec,(double)value);
#endif
    back = (REAL)atof(buf);
    if ( back == value ) break;
  }
  return n;
} /* end real_text() */

/*****************************************************************
*
*  functions: put_real(), put_short_real()
*
*  purpose:   Add a number as real_text() or %g writes it.
*/

void put_real(struct dumptext *t, REAL value, int width)
{ char buf[64];
  int n = real_text(buf,value);
  put_padded(t,buf,n,width);
} /* end put_real() */

void put_short_real(struct dumptext *t, double value)
{ char buf[64];
#ifdef FAST_REALS
  struct decimal d;
  unsigned long long digits;
  if ( short_real_fast && decimal_make(fabs(value),&d)
         && decimal_round(&d,6,&digits) )
  { int n = decimal_write(buf,value < 0.0,digits,6,d.point);
    put_padded(t,buf,n,0);
    return;
  }
#endif
  sprintf(buf,"%g",(double)value);
  put_text(t,buf);
} /* end put_short_real() */

/*****************************************************************
*
*  function: dumptext_line_ends()
*
*  purpose:  Write line ends as the text files of this system have them, for
*            a file that is open in binary mode.
*/

void dumptext_line_ends(struct dumptext *t)
{
#ifdef _WIN32
  size_t lines = 0;
  char *from,*to,*c;

  for ( c = t->s ; (c = memchr(c,'\n',t->s+t->length-c)) != NULL ; c++ )
    lines++;
  if ( lines == 0 ) return;
  dumptext_room(t,lines);
  from = t->s + t->length;
  to = from + lines;
  *to = 0;
  while ( to > from )
  { *(--to) = *(--from);
    if ( *to == '\n' ) *(--to) = '\r';
  }
  t->length += lines;
#endif
} /* end dumptext_line_ends() */
