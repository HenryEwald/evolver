/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: evalfast.c
*
*  Purpose: Compiles formulas of coordinates and parameters into a short
*           list of instructions on registers (a tape), which runs faster
*           than the expression tree.  eval() stays the authority: each
*           operation here has the meaning it has there.
*
*  Errors:  ef_run() raises none.  An operation that would raise one in
*           eval() gives NaN, and every operation passes a NaN operand on.
*           Both branches of ?:, && and || are evaluated, and an error in
*           the one that is not taken is dropped there, as eval() never
*           gets to it.  A result that is not finite makes ef_run() return
*           0; the caller then evaluates the tree, which raises the usual
*           message.  So 0 can also be returned where the tree has a value.
*
*  Globals: The values of global variables and of the gravity constant are
*           taken when the tape is compiled.  Compile again when they change.
*
*  Zeros:   Simplifying can change the sign of a zero.  Only atan2() could
*           show that, so it leaves those arguments to the tree.
*
*  Threads: ef_compile() and ef_free() belong to the thread that runs
*           commands.  ef_run() only reads the tape, so threads can share it.
*/

#include "include.h"
#include "ytab.h"
#include "evalfast.h"

int ef_refused_node;

/* Operations.  Constants and coordinates fill the first registers of a tape
   and are not instructions. */
enum { EF_CONST, EF_COORD,
       EF_ADD, EF_SUB, EF_MUL, EF_DIV, EF_NEG, EF_INV, EF_INTPOW, EF_POW,
       EF_LT, EF_LE, EF_EQ, EF_NE, EF_NOT, EF_AND, EF_OR, EF_SELECT,
       EF_MAX, EF_MIN, EF_ABS, EF_SQRT, EF_EXP, EF_LOG,
       EF_SIN, EF_COS, EF_TAN, EF_ASIN, EF_ACOS, EF_ATAN, EF_ATAN2,
       EF_TANH, EF_ASINH, EF_ACOSH, EF_ATANH };

struct ef_instr { unsigned short op,dst,a,b,c; };

struct ef_tape
{ int nform;      /* number of formulas */
  int nconst;     /* constants, in registers 0 to nconst-1 */
  int ncoord;     /* coordinates, in the registers after them */
  int ninstr;
  REAL *consts;
  int *coords;    /* index of each coordinate in the argument */
  int *out;       /* register of each formula's value */
  struct ef_instr *instr;
};

/* One value while compiling; its operands come before it. */
#define EF_MAXVALUES 4096
#define EF_MAXSTACK  256
struct ef_value
{ int op;
  int a,b,c;     /* operands, 0 if not used; a is the index for EF_COORD */
  int safe;      /* can neither fail nor hide an infinity, so 0*a is 0 */
  int reg;       /* register, or -1 if the value is not used */
  REAL real;     /* for EF_CONST */
};

struct ef_build
{ int count;
  int full;      /* too many values */
  struct ef_value v[EF_MAXVALUES];
};

#ifdef __GNUC__
#define EF_INLINE __inline__ __attribute__((always_inline))
#else
#define EF_INLINE
#endif

#define EF_NAN     (HUGE_VAL-HUGE_VAL)
#define EF_FINITE(x) ((x)-(x) == 0.0)

/*****************************************************************
*
*  function: ef_apply()
*
*  purpose:  One operation, for ef_run() and for folding constants.
*/

static EF_INLINE REAL ef_apply(
  int op,
  REAL a, REAL b, REAL c
)
{ switch ( op )
  { case EF_ADD: return a + b;
    case EF_SUB: return a - b;
    case EF_MUL: return a*b;
    case EF_DIV: return b == 0.0 ? EF_NAN : a/b;
    case EF_NEG: return -a;
    case EF_INV: return a == 0.0 ? EF_NAN : 1/a;

    case EF_INTPOW:  /* b is a positive integer */
    { REAL x = a;
      int n,k = (int)b;
      for ( n = 1 ; n < k ; n++ ) a *= x;
      return a;
    }
    case EF_POW:
      if ( a != a || b != b ) return EF_NAN;
      if ( a < 0.0 && floor(b) != b ) return EF_NAN;
      if ( a == 0.0 )
        return b < 0.0 ? EF_NAN : (b == 0.0 ? 1.0 : 0.0);
      return pow(a,b);

    case EF_LT: return a < b ? 1.0 : (a >= b ? 0.0 : EF_NAN);
    case EF_LE: return a <= b ? 1.0 : (a > b ? 0.0 : EF_NAN);
    case EF_EQ: return a == b ? 1.0 : ((a < b || a > b) ? 0.0 : EF_NAN);
    case EF_NE: return a == b ? 0.0 : ((a < b || a > b) ? 1.0 : EF_NAN);

    case EF_NOT: return a != a ? a : (a == 0.0 ? 1.0 : 0.0);
    case EF_AND:
      if ( a != a || a == 0.0 ) return a;
      return b != b ? b : (b == 0.0 ? 0.0 : 1.0);
    case EF_OR:
      if ( a != a ) return a;
      if ( a != 0.0 ) return 1.0;
      return b != b ? b : (b == 0.0 ? 0.0 : 1.0);
    case EF_SELECT: return a != a ? a : (a == 0.0 ? c : b);

    case EF_MAX: return a > b ? a : (a <= b ? b : EF_NAN);
    case EF_MIN: return a < b ? a : (a >= b ? b : EF_NAN);
    case EF_ABS: return fabs(a);
    case EF_SQRT:
      if ( a < 0.0 ) return a > -100*machine_eps ? 0.0 : EF_NAN;
      return sqrt(a);
    case EF_EXP: return exp(a);
    case EF_LOG: return a <= 0.0 ? EF_NAN : log(a);

    case EF_SIN: return sin(a);
    case EF_COS: return cos(a);
    case EF_TAN: return tan(a);
    case EF_ASIN: return a > 1.0 ? asin(1.0) : (a < -1.0 ? asin(-1.0) : asin(a));
    case EF_ACOS: return a > 1.0 ? 0.0 : (a < -1.0 ? M_PI : acos(a));
    case EF_ATAN: return atan(a);
    case EF_ATAN2:  /* the sign of a zero can matter here */
      if ( a == 0.0 && b <= 0.0 ) return EF_NAN;
      return atan2(a,b);

    case EF_TANH: return tanh(a);
    case EF_ASINH: return real_asinh(a);
    case EF_ACOSH:
      return a < 1.0 ? EF_NAN : 2*log(sqrt(a+1) + sqrt(a-1)) - log(2.0);
    case EF_ATANH: return fabs(a) >= 1.0 ? EF_NAN : atanh(a);
  }
  return EF_NAN;
} /* end ef_apply() */

/*****************************************************************
*
*  function: ef_new()
*
*  purpose:  Index of a value, which is new only if there is no equal one.
*            Returns 0, which is a valid index, when there is no room.
*/

static int ef_new(
  struct ef_build *w,
  int op,
  int a, int b, int c,
  REAL real
)
{ struct ef_value *v;
  int i;

  for ( i = w->count-1 ; i >= 0 ; i-- )
  { v = w->v + i;
    if ( v->op != op || v->a != a || v->b != b || v->c != c ) continue;
    if ( op != EF_CONST ) return i;
    /* 0 and -0 are different constants */
    if ( v->real == real && (real != 0.0 || 1/v->real == 1/real) ) return i;
  }
  if ( w->count >= EF_MAXVALUES )
  { w->full = 1;
    return 0;
  }
  v = w->v + w->count;
  v->op = op;
  v->a = a;
  v->b = b;
  v->c = c;
  v->real = real;
  v->reg = -1;
  switch ( op )
  { case EF_CONST: v->safe = EF_FINITE(real); break;
    case EF_COORD: v->safe = 1; break;
    case EF_ADD: case EF_SUB: case EF_MUL:
      v->safe = w->v[a].safe && w->v[b].safe; break;
    case EF_NEG: case EF_INTPOW: case EF_SIN: case EF_COS: case EF_EXP:
      v->safe = w->v[a].safe; break;
    default: v->safe = 0;
  }
  return w->count++;
} /* end ef_new() */

static int ef_const(
  struct ef_build *w,
  REAL real
)
{ return ef_new(w,EF_CONST,0,0,0,real);
}

static int ef_intpow (struct ef_build *,int,int);

#define IS_CONST(i)  (w->v[i].op == EF_CONST)
#define IS_REAL(i,x) (IS_CONST(i) && w->v[i].real == (x))

/*****************************************************************
*
*  function: ef_op()
*
*  purpose:  Index of the value of an operation, after simplifying.  Unused
*            operands are 0.
*/

static int ef_op(
  struct ef_build *w,
  int op,
  int a, int b, int c
)
{ int operands = op == EF_SELECT ? 3 :
       (op == EF_NEG || op == EF_INV || op == EF_NOT || (op >= EF_ABS && op != EF_ATAN2)) ? 1 : 2;
  int k;

  /* Fold constants.  An operation that fails stays, and fails in ef_run(). */
  if ( IS_CONST(a) && (operands < 2 || IS_CONST(b)) && (operands < 3 || IS_CONST(c)) )
  { REAL value = ef_apply(op,w->v[a].real,w->v[b].real,w->v[c].real);
    if ( EF_FINITE(value) ) return ef_const(w,value);
  }

  switch ( op )
  { case EF_ADD:
      if ( IS_REAL(a,0.0) ) return b;
      if ( IS_REAL(b,0.0) ) return a;
      break;
    case EF_SUB:
      if ( IS_REAL(b,0.0) ) return a;
      break;
    case EF_MUL:
      if ( IS_REAL(a,1.0) ) return b;
      if ( IS_REAL(b,1.0) ) return a;
      if ( (IS_REAL(a,0.0) && w->v[b].safe) || (IS_REAL(b,0.0) && w->v[a].safe) )
        return ef_const(w,0.0);
      break;
    case EF_DIV:
      if ( IS_REAL(b,1.0) ) return a;
      break;

    case EF_POW:
      /* Small powers as products.  Not below -1: the product can overflow
         where the power is just a small number. */
      if ( !IS_CONST(b) ) break;
      if ( IS_REAL(b,-1.0) ) return ef_op(w,EF_INV,a,0,0);
      for ( k = 0 ; k <= 8 ; k++ )
        if ( w->v[b].real == k ) return ef_intpow(w,a,k);
      break;

    /* The condition decides which operands eval() gets to. */
    case EF_SELECT:
      if ( IS_CONST(a) ) return w->v[a].real == 0.0 ? c : b;
      break;
    case EF_AND:
      if ( IS_REAL(a,0.0) ) return ef_const(w,0.0);
      break;
    case EF_OR:
      if ( IS_CONST(a) && w->v[a].real != 0.0 ) return ef_const(w,1.0);
      break;
  }

  if ( (op == EF_ADD || op == EF_MUL) && a > b ) { k = a; a = b; b = k; }
  return ef_new(w,op,a,b,c,0.0);
} /* end ef_op() */

/*****************************************************************
*
*  function: ef_intpow()
*
*  purpose:  Power by an integer constant, multiplied in the order of eval().
*/

static int ef_intpow(
  struct ef_build *w,
  int a,
  int n
)
{ int c = a;
  int k;

  if ( n == 0 )
  { if ( w->v[a].safe ) return ef_const(w,1.0);
    /* The power is 1, but the base can fail. */
    return ef_new(w,EF_POW,a,ef_const(w,0.0),0,0.0);
  }
  if ( n < -8 || n > 8 ) c = ef_op(w,EF_INTPOW,a,ef_const(w,fabs((REAL)n)),0);
  else for ( k = abs(n) ; k > 1 ; k-- ) c = ef_op(w,EF_MUL,c,a,0);
  return n < 0 ? ef_op(w,EF_INV,c,0,0) : c;
} /* end ef_intpow() */

/*****************************************************************
*
*  function: ef_global()
*
*  purpose:  Value of a real global variable.  Returns 0 for other names.
*/

static int ef_global(
  int name_id,
  REAL *value
)
{ struct locallist_t *localbase = NULL;
  struct global *g;

  if ( (name_id & ~GLOBMASK) == LOCALVAR ) return 0;
  g = globals(name_id);
  if ( g->flags & (ANY_TYPE|ARRAY_PARAM|STRINGVAL|DYNAMIC_LOAD_FUNC|CONSTRAINT_NAME|
        BOUNDARY_NAME|GLOB_LOCALVAR|FUNCTION_NAME|PROCEDURE_NAME|INTERNAL_NAME) )
    return 0;
  *value = g->value.real;
  return 1;
} /* end ef_global() */

/*****************************************************************
*
*  function: ef_formula()
*
*  purpose:  Adds the values of one formula.  Returns the index of its value,
*            or -1 if it cannot be compiled.
*/

static int ef_formula(
  struct ef_build *w,
  struct expnode *ex
)
{ int stack[EF_MAXSTACK+2];
  int top = 0;  /* stack[top] is the last value; stack[0] is not used */
  int a,b;
  REAL value;
  struct treenode *node;

  if ( ex == NULL || ex->start == NULL || ex->start[1].type != SETUP_FRAME_NODE )
    return -1;

#define EF_UNARY(name)  stack[top] = ef_op(w,name,stack[top],0,0); break
#define EF_BINARY(name) top--; stack[top] = ef_op(w,name,stack[top],stack[top+1],0); break
#define EF_SWAPPED(name) top--; stack[top] = ef_op(w,name,stack[top+1],stack[top],0); break

  for ( node = ex->start+2 ; node->type != FINISHED_NODE ; node++ )
  { if ( top >= EF_MAXSTACK || w->full ) return -1;
    switch ( node->type )
    { case PUSHCONST_NODE: stack[++top] = ef_const(w,node->op1.real); break;
      case PUSHPI_NODE: stack[++top] = ef_const(w,M_PI); break;
      case PUSHE_NODE: stack[++top] = ef_const(w,M_E); break;
      case PUSHG_NODE:
        stack[++top] = ef_const(w,web.gravflag ? web.grav_const : 0.0);
        break;
      case PUSHGLOBAL_NODE:
      case PUSH_PERM_GLOBAL_NODE:
        if ( !ef_global(node->op1.name_id,&value) ) goto refuse;
        stack[++top] = ef_const(w,value);
        break;
      case PUSHPARAM_NODE:
        stack[++top] = ef_new(w,EF_COORD,node->op1.coordnum,0,0,0.0);
        break;

      case PLUS_NODE: EF_BINARY(EF_ADD);
      case MINUS_NODE:
      case EQUATE_NODE: EF_BINARY(EF_SUB);
      case TIMES_NODE: EF_BINARY(EF_MUL);
      case DIVIDE_NODE: EF_BINARY(EF_DIV);
      case CHS_NODE: EF_UNARY(EF_NEG);
      case INV_NODE: EF_UNARY(EF_INV);
      case SQR_NODE: stack[top] = ef_op(w,EF_MUL,stack[top],stack[top],0); break;
      case INTPOW_NODE: stack[top] = ef_intpow(w,stack[top],node->op1.intpow); break;
      case POW_NODE: EF_BINARY(EF_POW);

      case GT_NODE: EF_SWAPPED(EF_LT);
      case GE_NODE: EF_SWAPPED(EF_LE);
      case LT_NODE: EF_BINARY(EF_LT);
      case LE_NODE: EF_BINARY(EF_LE);
      case EQ_NODE: EF_BINARY(EF_EQ);
      case NE_NODE: EF_BINARY(EF_NE);
      case NOT_NODE: EF_UNARY(EF_NOT);
      case AND_NODE:
      case OR_NODE: break;  /* between the operands */
      case CONJUNCTION_END_NODE:
        if ( node[node->left].type == AND_NODE ) { EF_BINARY(EF_AND); }
        else { EF_BINARY(EF_OR); }
        break;
      case COND_TEST_NODE:
      case COND_EXPR_NODE: break; /* condition and first value stay on the stack */
      case COND_ELSE_NODE:
        top -= 2;
        stack[top] = ef_op(w,EF_SELECT,stack[top],stack[top+1],stack[top+2]);
        break;

      case MAXIMUM_NODE: EF_BINARY(EF_MAX);
      case MINIMUM_NODE: EF_BINARY(EF_MIN);
      case ABS_NODE: EF_UNARY(EF_ABS);
      case SQRT_NODE: EF_UNARY(EF_SQRT);
      case EXP_NODE: EF_UNARY(EF_EXP);
      case LOG_NODE: EF_UNARY(EF_LOG);
      case SIN_NODE: EF_UNARY(EF_SIN);
      case COS_NODE: EF_UNARY(EF_COS);
      case TAN_NODE: EF_UNARY(EF_TAN);
      case ASIN_NODE: EF_UNARY(EF_ASIN);
      case ACOS_NODE: EF_UNARY(EF_ACOS);
      case ATAN_NODE: EF_UNARY(EF_ATAN);
      case ATAN2_NODE: EF_BINARY(EF_ATAN2);
      case SINH_NODE:
      case COSH_NODE: /* as in eval(), so the two can share the exponentials */
        a = ef_op(w,EF_EXP,stack[top],0,0);
        b = ef_op(w,EF_EXP,ef_op(w,EF_NEG,stack[top],0,0),0,0);
        a = ef_op(w,node->type == SINH_NODE ? EF_SUB : EF_ADD,a,b,0);
        stack[top] = ef_op(w,EF_MUL,a,ef_const(w,0.5),0);
        break;
      case TANH_NODE: EF_UNARY(EF_TANH);
      case ASINH_NODE: EF_UNARY(EF_ASINH);
      case ACOSH_NODE: EF_UNARY(EF_ACOSH);
      case ATANH_NODE: EF_UNARY(EF_ATANH);

      default: goto refuse;
    }
  }
  return (top == 1 && !w->full) ? stack[1] : -1;

refuse:
  ef_refused_node = node->type;
  return -1;
} /* end ef_formula() */

/*****************************************************************
*
*  function: ef_mark()
*
*  purpose:  Marks the values that the outputs need, by reg = 0.
*/

static void ef_mark(
  struct ef_build *w,
  int *out,
  int n
)
{ int i;

  for ( i = 0 ; i < n ; i++ ) w->v[out[i]].reg = 0;
  for ( i = w->count-1 ; i >= 0 ; i-- )
  { struct ef_value *v = w->v + i;
    if ( v->reg < 0 || v->op == EF_CONST || v->op == EF_COORD ) continue;
    /* An unused operand is 0; using that value too costs one register. */
    w->v[v->a].reg = w->v[v->b].reg = w->v[v->c].reg = 0;
  }
} /* end ef_mark() */

/*****************************************************************
*
*  function: ef_compile()
*
*  purpose:  Compiles n formulas of pcount parameters into one tape, with
*            derivatives up to the given order.  Returns 0 if it cannot;
*            the caller then keeps to the trees.
*/

int ef_compile(
  struct expnode **ex,
  int n,
  int pcount,
  int order,
  struct ef_tape **t
)
{ struct ef_build *w;
  struct ef_tape *tape;
  int *out;
  int i,reg,pass,size;

  *t = NULL;
  ef_refused_node = 0;
  if ( n < 1 || pcount < 0 || order < 0 || order > EF_MAXORDER ) return 0;

  /* Blocks that a reload does not free, so that the owner always can. */
  w = (struct ef_build *)my_list_calloc(1,sizeof(struct ef_build),ETERNAL_BLOCK);
  out = (int *)my_list_calloc(n,sizeof(int),ETERNAL_BLOCK);
  for ( i = 0 ; i < n ; i++ )
    if ( (out[i] = ef_formula(w,ex[i])) < 0 ) goto failed;
  ef_mark(w,out,n);

  tape = (struct ef_tape *)my_list_calloc(1,sizeof(struct ef_tape),ETERNAL_BLOCK);
  *t = tape;
  tape->nform = n;
  tape->out = out;
  for ( i = 0 ; i < w->count ; i++ )
    if ( w->v[i].reg >= 0 )
      switch ( w->v[i].op )
      { case EF_CONST: tape->nconst++; break;
        case EF_COORD: tape->ncoord++; break;
        default: tape->ninstr++;
      }
  if ( tape->nconst + tape->ncoord + tape->ninstr > EF_MAXREGS ) goto failed;

  size = tape->nconst > 0 ? tape->nconst : 1;
  tape->consts = (REAL *)my_list_calloc(size,sizeof(REAL),ETERNAL_BLOCK);
  size = tape->ncoord > 0 ? tape->ncoord : 1;
  tape->coords = (int *)my_list_calloc(size,sizeof(int),ETERNAL_BLOCK);
  size = tape->ninstr > 0 ? tape->ninstr : 1;
  tape->instr = (struct ef_instr *)my_list_calloc(size,sizeof(struct ef_instr),ETERNAL_BLOCK);

  /* Registers: the constants, the coordinates, then one per instruction. */
  reg = 0;
  for ( pass = EF_CONST ; pass <= EF_ADD ; pass++ )
    for ( i = 0 ; i < w->count ; i++ )
    { struct ef_value *v = w->v + i;
      if ( v->reg < 0 || (v->op < EF_ADD ? v->op : EF_ADD) != pass ) continue;
      v->reg = reg++;
      if ( pass == EF_CONST ) tape->consts[v->reg] = v->real;
      else if ( pass == EF_COORD ) tape->coords[v->reg - tape->nconst] = v->a;
      else
      { struct ef_instr *p = tape->instr + v->reg - tape->nconst - tape->ncoord;
        p->op = (unsigned short)v->op;
        p->dst = (unsigned short)v->reg;
        p->a = (unsigned short)w->v[v->a].reg;
        p->b = (unsigned short)w->v[v->b].reg;
        p->c = (unsigned short)w->v[v->c].reg;
      }
    }
  for ( i = 0 ; i < n ; i++ ) out[i] = w->v[out[i]].reg;
  list_free((char *)w,ETERNAL_BLOCK);
  return 1;

failed:
  if ( *t ) ef_free(*t);
  else list_free((char *)out,ETERNAL_BLOCK);
  list_free((char *)w,ETERNAL_BLOCK);
  *t = NULL;
  return 0;
} /* end ef_compile() */

/*****************************************************************
*
*  function: ef_run()
*
*  purpose:  Values of the formulas at x.  Returns 0, with f not set, when
*            the tree has to be evaluated instead.
*/

int ef_run(
  const struct ef_tape *t,
  const REAL *x,
  REAL *f,      /* one value for each formula */
  REAL *df,     /* derivatives; not used, see EF_MAXORDER */
  REAL *d2f
)
{ REAL r[EF_MAXREGS];
  const struct ef_instr *p = t->instr;
  const struct ef_instr *end = p + t->ninstr;
  int i;

  for ( i = 0 ; i < t->nconst ; i++ ) r[i] = t->consts[i];
  for ( i = 0 ; i < t->ncoord ; i++ ) r[t->nconst+i] = x[t->coords[i]];
  for ( ; p < end ; p++ )
    r[p->dst] = ef_apply(p->op,r[p->a],r[p->b],r[p->c]);

  for ( i = 0 ; i < t->nform ; i++ )
    if ( !EF_FINITE(r[t->out[i]]) ) return 0;
  for ( i = 0 ; i < t->nform ; i++ ) f[i] = r[t->out[i]];
  return 1;
} /* end ef_run() */

/*****************************************************************
*
*  function: ef_free()
*
*  purpose:  Frees a tape.
*/

void ef_free(
  struct ef_tape *t
)
{ if ( t == NULL ) return;
  if ( t->consts ) list_free((char *)t->consts,ETERNAL_BLOCK);
  if ( t->coords ) list_free((char *)t->coords,ETERNAL_BLOCK);
  if ( t->instr ) list_free((char *)t->instr,ETERNAL_BLOCK);
  if ( t->out ) list_free((char *)t->out,ETERNAL_BLOCK);
  list_free((char *)t,ETERNAL_BLOCK);
} /* end ef_free() */
