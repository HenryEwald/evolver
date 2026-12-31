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
*  Order 1: The derivative rules, also at kinks, are those of eval_all().  An
*           error that only eval_all() raises, as for asin(1), is put in the
*           value, which passes it on.  So a derivative that is always zero
*           needs no instruction.  A varying exponent on a base that is not
*           positive is left to the tree.
*
*  Order 2: The derivatives are differentiated once more, one triangle only.
*           The errors are then those of eval_second(), also when only the
*           value or the first derivatives are asked for.
*
*  Threads: ef_compile() and ef_free() belong to the thread that runs
*           commands.  ef_run() only reads the tape, so threads can share it.
*
*  Use:     The second half of the file keeps the tapes of the model.  A tape
*           belongs to the first node of its expression tree, whose setup node
*           has the number of its entry in the table.  Copies of an expnode
*           share the tree and so the tape.  free_expr() and reset_web() drop
*           the entries.  Only formulas of constraints, boundaries, method
*           instances, mobility and metric get an entry.
*
*           A tape is made once its formula has been evaluated EF_WORTH times
*           from the tree since the last tape was made, so a short pass never
*           pays for one.  Each evaluation compares the globals
*           in the formula with the values the tape was made for.  Two tapes
*           are kept for each order, so that a value can be switched back.
*           A global that changes during a pass, as another formula assigns
*           it, leaves its formulas to the tree after two tapes in that pass.
*           ef_ready() makes the tapes between passes.  A tape and its tree
*           differ in the last digits, so all thread counts have to change
*           over at the same evaluation.  For the same reason reuse.c asks
*           ef_misses() whether a pass was done with tapes only.
*           Before the first pass for derivatives of a quantity on a large
*           surface, ef_expect() makes them, since that pass would otherwise
*           go through the trees for all elements.
*
*           The vector integrand of a method instance also has an entry of its
*           own, a group, whose tape gives all components at all Gauss points
*           of an element at once.  gauss_formulas() asks for it.  So does
*           the content integrand of a constraint, for edge_formulas().
*
*           ef_eval_at() also remembers the value and gradient of up to two
*           constraints for each vertex, at the point where the vertex was
*           projected last.
*
*  Switch:  EVOLVER_FORMULAS=tree   never use tapes
*           EVOLVER_FORMULAS=fast   the default
*           EVOLVER_FORMULAS=check  use the trees, and raise error 8776 where
*                    a tape differs by more than a relative change of 1e-12
*                    in each of its operations explains
*/

#include "include.h"
#include "ytab.h"
#include "evalfast.h"

int ef_refused_node;

/* Operations.  Constants and coordinates fill the first registers of a tape
   and are not instructions. */
enum { EF_CONST, EF_COORD,
       EF_ADD, EF_SUB, EF_MUL, EF_DIV, EF_NEG, EF_INV, EF_INTPOW, EF_POW,
       /* powers in tapes with derivatives, and the two partials of a power */
       EF_POW_D, EF_POW_VARY, EF_POW_DX, EF_POW_DY,
       /* the same with second derivatives, and the second partials */
       EF_POW_D2, EF_POW_VARY2, EF_POW_XX, EF_POW_XY, EF_POW_YY,
       EF_MUL_D,  /* product that fails when it is too small to be accurate */
       EF_LT, EF_LE, EF_EQ, EF_NE, EF_NOT, EF_AND, EF_OR, EF_SELECT,
       EF_MAX, EF_MIN, EF_ABS, EF_SQRT, EF_EXP, EF_LOG,
       EF_SIN, EF_COS, EF_TAN, EF_ASIN, EF_ACOS, EF_ATAN, EF_ATAN2,
       EF_SINH, EF_COSH, EF_TANH, EF_ASINH, EF_ACOSH, EF_ATANH,
       /* in tapes with derivatives */
       EF_ASIN_D, EF_ACOS_D, EF_ACOSH_D,
       /* inverse, but 0 for 0: there sqrt has derivative 0 and a quotient fails */
       EF_INV_D,
       /* derivatives of abs, tanh, asinh and acosh */
       EF_ABS_DX, EF_TANH_DX, EF_ASINH_DX, EF_ACOSH_DX,
       EF_ATAN2_DX, /* a/(a^2+b^2), for the derivatives of atan2 */
       EF_ONE_SQR,  /* 1-a^2, for the derivatives of asin, acos and atanh */
       EF_SQRT_D2   /* fails for every negative number, as in eval_second() */
     };

struct ef_instr { unsigned short op,dst,a,b,c; };

struct ef_tape
{ int nform;      /* number of formulas */
  int pcount;     /* number of parameters */
  int order;      /* highest derivative */
  long serial;    /* of the tapes in the table: a number that no other has */
  int nconst;     /* constants, in registers 0 to nconst-1 */
  int ncoord;     /* coordinates, in the registers after them */
  int ninstr;
  REAL *consts;
  int *coords;    /* index of each coordinate in the argument */
  int *out;       /* register of each formula's value */
  int nused;      /* formulas that are not always zero */
  int *used;      /* and which */
  int nslope;     /* derivatives that are not always zero */
  int *slope;     /* two numbers for each: its register and its place */
  int ncurve;     /* second derivatives that are not always zero */
  int *curve;     /* three for each: its register, its place and the mirrored one */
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
  int base,power; /* an EF_MUL that is a power of an earlier value; else 0 */
  /* The gradient is the value `slope' times the gradient of the value `root',
     so functions of one value cost one product for each function, not one for
     each parameter.  root is -1 if the gradient is always zero. */
  int root,slope;
};

#define EF_MAXPARAMS MAXPARTIALS
/* Room for the results of MAXCOORD formulas of 2*MAXCOORD arguments. */
#define EF_MAXOUT (MAXCOORD*(1+2*MAXCOORD+4*MAXCOORD*MAXCOORD))
struct ef_build
{ int count;
  int full;      /* too many values */
  int order;
  int pcount;
  int grad[EF_MAXVALUES][EF_MAXPARAMS]; /* of values that are their own root */
  struct ef_value v[EF_MAXVALUES];
};

#ifdef __GNUC__
#define EF_INLINE __inline__ __attribute__((always_inline))
#else
#define EF_INLINE
#endif

/* Largest relative difference that EVOLVER_FORMULAS=check accepts. */
#define EF_TOLERANCE 1e-12

#define EF_NAN     (HUGE_VAL-HUGE_VAL)
#define EF_FINITE(x) ((x)-(x) == 0.0)
/* the power c can be divided by its base a twice without a loss of digits */
#define EF_MODERATE(a,c) (fabs(a) > 1e-20 && fabs(a) < 1e20 && \
                          fabs(c) > 1e-250 && fabs(c) < 1e250)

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

    case EF_POW_D:   /* errors of power_partials(), exponent not varying */
    case EF_POW_VARY:
      if ( a != a || b != b ) return EF_NAN;
      if ( op == EF_POW_VARY && (a < 0.0 || (a == 0.0 && b < 1.0)) ) return EF_NAN;
      if ( a < 0.0 && floor(b) != b ) return EF_NAN;
      if ( a == 0.0 )
        return b == 0.0 ? 1.0 : (b < 1.0 ? EF_NAN : 0.0);
      return pow(a,b);
    case EF_POW_DX:  /* c is the power */
      if ( a == 0.0 ) return b == 1.0 ? 1.0 : 0.0;
      if ( b == 0.0 ) return 0.0;
      if ( fabs(c) > 1e-250 && fabs(c) < 1e250 ) return b*(c/a);
      return b*pow(a,b-1);
    case EF_POW_DY:
      return a == 0.0 ? 0.0 : c*log(a);

    case EF_POW_D2:    /* the same with order 2 */
    case EF_POW_VARY2:
      if ( a != a || b != b ) return EF_NAN;
      if ( op == EF_POW_VARY2 && (a < 0.0 || (a == 0.0 && b < 2.0)) ) return EF_NAN;
      if ( a < 0.0 && floor(b) != b ) return EF_NAN;
      if ( a == 0.0 )
        return b == 0.0 ? 1.0 : ((b < 2.0 && b != 1.0) ? EF_NAN : 0.0);
      return pow(a,b);
    case EF_POW_XX:
      if ( a == 0.0 ) return b == 2.0 ? 2.0 : 0.0;
      if ( b == 0.0 || b == 1.0 ) return 0.0;
      if ( EF_MODERATE(a,c) ) return b*(b-1)*(c/a/a);
      return b*(b-1)*pow(a,b-2);
    case EF_POW_XY:
      if ( a == 0.0 ) return 0.0;
      return (EF_MODERATE(a,c) ? c/a : pow(a,b-1))*(1 + b*log(a));
    case EF_POW_YY:
      return a == 0.0 ? 0.0 : c*log(a)*log(a);

    case EF_MUL_D:
    { REAL y = a*b;
      return (fabs(y) < 1e-290 && a != 0.0 && b != 0.0) ? EF_NAN : y;
    }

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

    case EF_SINH: return sinh(a);
    case EF_COSH: return cosh(a);
    case EF_TANH: return tanh(a);
    case EF_ASINH: return real_asinh(a);
    case EF_ACOSH:
      return a < 1.0 ? EF_NAN : real_acosh(a);
    case EF_ATANH: return fabs(a) >= 1.0 ? EF_NAN : atanh(a);

    case EF_ASIN_D: return fabs(a) >= 1.0 ? EF_NAN : asin(a);
    case EF_ACOS_D: return fabs(a) >= 1.0 ? EF_NAN : acos(a);
    case EF_ACOSH_D:
      return a <= 1.0 ? EF_NAN : real_acosh(a);
    case EF_INV_D: return a == 0.0 ? 0.0 : 1/a;
    case EF_ABS_DX: return a < 0.0 ? -1.0 : 1.0;
    case EF_TANH_DX: { REAL y = 1/cosh(a); return y*y; }
    case EF_ASINH_DX: return 1/hypot(1.0,a);
    case EF_ACOSH_DX: return acosh_slope(a);
    case EF_ATAN2_DX:  /* fails when it is too small to be accurate */
    { REAL scale = atan2_scale(a,b), y;
      if ( a == 0.0 && b != 0.0 ) return 0.0;
      a /= scale;
      b /= scale;
      y = a/(a*a + b*b)/scale;
      return fabs(y) < 1e-290 ? EF_NAN : y;
    }
    case EF_ONE_SQR: return (1 - a)*(1 + a);
    case EF_SQRT_D2: return a < 0.0 ? EF_NAN : sqrt(a);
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
  v->base = v->power = 0;
  if ( op == EF_MUL )
  { if ( a == b ) { v->base = a; v->power = 2; }
    else if ( w->v[a].power && w->v[a].base == b )
    { v->base = b; v->power = w->v[a].power + 1; }
    else if ( w->v[b].power && w->v[b].base == a )
    { v->base = a; v->power = w->v[b].power + 1; }
  }
  switch ( op )
  { case EF_CONST: v->safe = EF_FINITE(real); break;
    case EF_COORD: v->safe = 1; break;
    case EF_ADD: case EF_SUB: case EF_MUL:
      v->safe = w->v[a].safe && w->v[b].safe; break;
    case EF_NEG: case EF_INTPOW: case EF_SIN: case EF_COS: case EF_EXP:
    case EF_SINH: case EF_COSH:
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

/* Number of operands of an operation */
static int ef_operands(
  int op
)
{ switch ( op )
  { case EF_CONST: case EF_COORD: return 0;
    case EF_SELECT: case EF_POW_DX: case EF_POW_DY:
    case EF_POW_XX: case EF_POW_XY: case EF_POW_YY: return 3;
    case EF_NEG: case EF_INV: case EF_NOT: return 1;
    case EF_ATAN2: case EF_ATAN2_DX: return 2;
  }
  return op >= EF_ABS ? 1 : 2;
} /* end ef_operands() */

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
{ int operands = ef_operands(op);
  int k;

  if ( w->order > 0 ) switch ( op )
  { case EF_POW:   /* a constant base has no gradient that could fail */
      op = (w->order > 1 && !IS_CONST(a)) ? EF_POW_D2 : EF_POW_D;
      break;
    case EF_SQRT:  if ( w->order > 1 ) op = EF_SQRT_D2; break;
    case EF_ASIN:  op = EF_ASIN_D; break;
    case EF_ACOS:  op = EF_ACOS_D; break;
    case EF_ACOSH: op = EF_ACOSH_D; break;
  }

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
      if ( IS_REAL(a,1.0) ) return ef_op(w,EF_INV,b,0,0);
      break;

    case EF_POW:
    case EF_POW_D:
    case EF_POW_D2:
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
  int order,
  REAL *value
)
{ struct locallist_t *localbase = NULL;
  struct global *g;

  if ( (name_id & ~GLOBMASK) == LOCALVAR ) return 0;
  g = globals(name_id);
  if ( g->flags & (ANY_TYPE|ARRAY_PARAM|STRINGVAL|DYNAMIC_LOAD_FUNC|CONSTRAINT_NAME|
        BOUNDARY_NAME|GLOB_LOCALVAR|FUNCTION_NAME|PROCEDURE_NAME|INTERNAL_NAME) )
    return 0;
  /* A formula assigned it, so eval_all() and eval_second() give it derivatives. */
  if ( order > 0 && g->attr.varstuff.gradhess ) return 0;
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
        if ( !ef_global(node->op1.name_id,w->order,&value) ) goto refuse;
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
      case SINH_NODE: EF_UNARY(EF_SINH);
      case COSH_NODE: EF_UNARY(EF_COSH);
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
*  functions: ef_split(), ef_scale()
*
*  purpose:  Derivatives keep a constant factor outermost, so that constants
*            merge.  ef_split() takes it off: value i is c times the value
*            returned, or c itself if that is -1.  ef_scale() puts it back.
*/

static int ef_split(
  struct ef_build *w,
  int i,
  REAL *c
)
{ struct ef_value *v = w->v + i;

  *c = 1.0;
  if ( v->op == EF_CONST ) { *c = v->real; return -1; }
  if ( v->op == EF_NEG ) { *c = -1.0; return v->a; }
  if ( v->op == EF_MUL && IS_CONST(v->a) ) { *c = w->v[v->a].real; return v->b; }
  if ( v->op == EF_MUL && IS_CONST(v->b) ) { *c = w->v[v->b].real; return v->a; }
  return i;
} /* end ef_split() */

static int ef_scale(
  struct ef_build *w,
  REAL c,
  int i
)
{ if ( i < 0 ) return ef_const(w,c);
  if ( c == -1.0 ) return ef_op(w,EF_NEG,i,0,0);
  return ef_op(w,EF_MUL,ef_const(w,c),i,0);
} /* end ef_scale() */

/*****************************************************************
*
*  functions: ef_dmul(), ef_dmul_checked(), ef_dadd(), ef_dselect()
*
*  purpose:  Operations on derivatives.  Zero times anything is zero, since
*            the values pass on the errors.
*/

static int ef_dmul(
  struct ef_build *w,
  int a, int b
)
{ REAL ca,cb,c;
  int pa,pb,k;

  if ( IS_REAL(a,0.0) || IS_REAL(b,0.0) ) return ef_const(w,0.0);
  pa = ef_split(w,a,&ca);
  pb = ef_split(w,b,&cb);
  c = ca*cb;
  if ( !(fabs(c) > 1e-200 && fabs(c) < 1e200) ) return ef_op(w,EF_MUL,a,b,0);
  if ( pa < 0 || pb < 0 ) return ef_scale(w,c,pa < 0 ? pb : pa);
  /* A quotient that is there already saves the product with the inverse. */
  if ( w->v[pa].op == EF_INV_D ) { k = pa; pa = pb; pb = k; }
  if ( w->v[pb].op == EF_INV_D )
    for ( k = w->count-1 ; k >= 0 ; k-- )
      if ( w->v[k].op == EF_DIV && w->v[k].a == pa && w->v[k].b == w->v[pb].a )
        return ef_scale(w,c,k);
  return ef_scale(w,c,ef_op(w,EF_MUL,pa,pb,0));
} /* end ef_dmul() */

/* Product of two values that can both be small where the derivative is not. */
static int ef_dmul_checked(
  struct ef_build *w,
  int a, int b
)
{ REAL c;
  int p = ef_split(w,a,&c);

  if ( p >= 0 && IS_CONST(b) &&
       (fabs(w->v[b].real) < 1e-100 || fabs(w->v[b].real) > 1e100) )
    ;  /* such a constant is checked like a value */
  else if ( p < 0 || IS_CONST(b) ) return ef_dmul(w,a,b);
  return ef_dmul(w,ef_const(w,c),ef_op(w,EF_MUL_D,p,b,0));
} /* end ef_dmul_checked() */

static int ef_dadd(
  struct ef_build *w,
  int a, int b
)
{ REAL ca,cb;
  int pa,pb;

  if ( IS_REAL(a,0.0) ) return b;
  if ( IS_REAL(b,0.0) ) return a;
  pa = ef_split(w,a,&ca);
  pb = ef_split(w,b,&cb);
  if ( pa >= 0 && pb >= 0 )
  { if ( ca == cb ) return ef_scale(w,ca,ef_op(w,EF_ADD,pa,pb,0));
    if ( ca == -cb )
      return ca > 0.0 ? ef_scale(w,ca,ef_op(w,EF_SUB,pa,pb,0)) :
                        ef_scale(w,cb,ef_op(w,EF_SUB,pb,pa,0));
    if ( cb == -1.0 ) return ef_op(w,EF_SUB,a,pb,0);
    if ( ca == -1.0 ) return ef_op(w,EF_SUB,b,pa,0);
  }
  return ef_op(w,EF_ADD,a,b,0);
} /* end ef_dadd() */

static int ef_dselect(
  struct ef_build *w,
  int test,
  int a, int b
)
{ return a == b ? a : ef_op(w,EF_SELECT,test,a,b);
} /* end ef_dselect() */

/* Derivative of value i by parameter k. */
static int ef_partial(
  struct ef_build *w,
  int i, int k
)
{ int root = w->v[i].root;
  return root < 0 ? ef_const(w,0.0) : ef_dmul(w,w->v[i].slope,w->grad[root][k]);
} /* end ef_partial() */

/* Gives value i the gradient of the value root, times slope. */
static void ef_link(
  struct ef_build *w,
  int i,
  int root,
  int slope
)
{ w->v[i].root = IS_REAL(slope,0.0) ? -1 : root;
  w->v[i].slope = slope;
} /* end ef_link() */

/*****************************************************************
*
*  function: ef_join()
*
*  purpose:  Gradient of value i with operands a and b, or if test >= 0 the
*            gradient of a where test is true, else of b.  sa and sb take the
*            place of the slopes of a and b.
*/

static void ef_join(
  struct ef_build *w,
  int i,
  int test,
  int a, int sa,
  int b, int sb
)
{ int ra = w->v[a].root, rb = w->v[b].root;
  int zero = ef_const(w,0.0);
  int root = ra < 0 ? rb : ra;
  int k,some = 0;

  w->v[i].root = -1;
  if ( root < 0 ) return;
  if ( ra < 0 ) sa = zero;
  if ( rb < 0 ) sb = zero;
  if ( test < 0 )
  { if ( ra < 0 || rb < 0 || ra == rb )
    { ef_link(w,i,root,ef_dadd(w,sa,sb));
      return;
    }
  }
  /* In a branch that is not taken the gradient of the root can fail, and zero
     times that is not zero.  The gradient of a coordinate cannot. */
  else if ( ra == rb || ((ra < 0 || rb < 0) && w->v[root].op == EF_COORD) )
  { ef_link(w,i,root,ef_dselect(w,test,sa,sb));
    return;
  }

  for ( k = 0 ; k < w->pcount ; k++ )
  { int da = ra < 0 ? zero : ef_dmul(w,sa,w->grad[ra][k]);
    int db = rb < 0 ? zero : ef_dmul(w,sb,w->grad[rb][k]);
    int d = test < 0 ? ef_dadd(w,da,db) : ef_dselect(w,test,da,db);
    w->grad[i][k] = d;
    if ( !IS_REAL(d,0.0) ) some = 1;
  }
  if ( some ) ef_link(w,i,i,ef_const(w,1.0));
} /* end ef_join() */

/* Gradient of value i with operands a and b: fa*grad(a) + fb*grad(b). */
static void ef_chain(
  struct ef_build *w,
  int i,
  int a, int fa,
  int b, int fb
)
{ if ( w->v[a].root >= 0 ) fa = ef_dmul(w,fa,w->v[a].slope);
  if ( w->v[b].root >= 0 ) fb = ef_dmul(w,fb,w->v[b].slope);
  ef_join(w,i,-1,a,fa,b,fb);
} /* end ef_chain() */

/*****************************************************************
*
*  function: ef_gradient()
*
*  purpose:  Finds the gradient of value i, whose operands have theirs.
*            The rules are those of eval_all(); those for the operations that
*            only derivatives have give the second derivatives of
*            eval_second().
*/

static void ef_gradient(
  struct ef_build *w,
  int i
)
{ int op = w->v[i].op, a = w->v[i].a, b = w->v[i].b, c = w->v[i].c;
  int one = ef_const(w,1.0), minus = ef_const(w,-1.0);
  int k,f = minus;

  w->v[i].root = -1;
  switch ( op )
  { case EF_COORD:
      if ( a >= w->pcount ) return;
      for ( k = 0 ; k < w->pcount ; k++ )
        w->grad[i][k] = ef_const(w,k == a ? 1.0 : 0.0);
      ef_link(w,i,i,one);
      return;

    case EF_ADD: ef_chain(w,i,a,one,b,one); return;
    case EF_SUB: ef_chain(w,i,a,one,b,minus); return;
    case EF_MUL:
      if ( w->v[i].power )
      { /* the other factor is the next lower power */
        int base = w->v[i].base;
        f = ef_dmul(w,ef_const(w,(REAL)w->v[i].power),a == base ? b : a);
        a = base;
        break;
      }
      ef_chain(w,i,a,b,b,a);
      return;
    case EF_MUL_D:  /* checked again, as its factors can be small */
      f = w->v[a].root < 0 ? one : ef_dmul_checked(w,b,w->v[a].slope);
      k = w->v[b].root < 0 ? one : ef_dmul_checked(w,a,w->v[b].slope);
      ef_join(w,i,-1,a,f,b,k);
      return;
    case EF_DIV:
      if ( w->v[a].root < 0 && w->v[b].root < 0 ) return;
      f = ef_op(w,EF_INV_D,b,0,0);
      if ( w->v[b].root < 0 )
      { ef_chain(w,i,a,f,b,one);
        return;
      }
      /* The slope of b first: it is often large where the quotient is small. */
      k = ef_dmul_checked(w,ef_dmul(w,i,w->v[b].slope),f);
      if ( w->v[a].root >= 0 ) f = ef_dmul(w,f,w->v[a].slope);
      ef_join(w,i,-1,a,f,b,ef_dmul(w,minus,k));
      return;

    case EF_POW_D:
    case EF_POW_VARY:
    case EF_POW_D2:
    case EF_POW_VARY2:
      if ( w->v[b].root >= 0 ) w->v[i].op = w->order > 1 ? EF_POW_VARY2 : EF_POW_VARY;
      if ( w->v[a].root < 0 && w->v[b].root < 0 ) return;
      f = w->v[a].root < 0 ? one : ef_op(w,EF_POW_DX,a,b,i);
      ef_chain(w,i,a,f,b,w->v[b].root < 0 ? one : ef_op(w,EF_POW_DY,a,b,i));
      return;
    case EF_POW_DX:
    case EF_POW_DY:  /* c is the power, and has its own gradient from a and b */
      f = w->v[a].root < 0 ? one : ef_op(w,op == EF_POW_DX ? EF_POW_XX : EF_POW_XY,a,b,c);
      k = w->v[b].root < 0 ? one : ef_op(w,op == EF_POW_DX ? EF_POW_XY : EF_POW_YY,a,b,c);
      ef_chain(w,i,a,f,b,k);
      return;
    case EF_ATAN2:
      if ( w->v[a].root < 0 && w->v[b].root < 0 ) return;
      f = ef_op(w,EF_ATAN2_DX,b,a,0);
      k = ef_op(w,EF_ATAN2_DX,a,b,0);
      if ( w->v[a].root >= 0 ) f = ef_dmul_checked(w,f,w->v[a].slope);
      if ( w->v[b].root >= 0 ) k = ef_dmul_checked(w,k,w->v[b].slope);
      ef_join(w,i,-1,a,f,b,ef_dmul(w,minus,k));
      return;
    case EF_ATAN2_DX:
    { /* With k = b/(a^2+b^2) the partials are k^2-i^2 and -2*i*k.  The slopes
         are multiplied in first: the squares can be out of range alone. */
      int fa = one, fb = one;
      k = ef_op(w,EF_ATAN2_DX,b,a,0);
      if ( w->v[a].root >= 0 )
        fa = ef_dmul_checked(w,ef_dmul(w,ef_op(w,EF_SUB,k,i,0),w->v[a].slope),
                 ef_op(w,EF_ADD,k,i,0));
      if ( w->v[b].root >= 0 )
        fb = ef_dmul(w,ef_const(w,-2.0),
                 ef_dmul_checked(w,ef_dmul(w,i,w->v[b].slope),k));
      ef_join(w,i,-1,a,fa,b,fb);
      return;
    }

    case EF_SELECT:
      ef_join(w,i,a,b,w->v[b].slope,c,w->v[c].slope);
      return;
    case EF_MAX:
    case EF_MIN:  /* the first operand where they are equal */
      if ( w->v[a].root < 0 && w->v[b].root < 0 ) return;
      f = op == EF_MAX ? ef_op(w,EF_LT,a,b,0) : ef_op(w,EF_LT,b,a,0);
      ef_join(w,i,f,b,w->v[b].slope,a,w->v[a].slope);
      return;

    case EF_CONST: case EF_LT: case EF_LE: case EF_EQ: case EF_NE:
    case EF_NOT: case EF_AND: case EF_OR: case EF_ABS_DX:
      return;
  }

  /* Functions of one value a, with derivative f */
  if ( w->v[a].root < 0 ) return;
  switch ( op )
  { case EF_MUL: break;  /* a power, see above */
    case EF_NEG: f = minus; break;
    case EF_INV:
    case EF_INV_D:
      f = ef_dmul_checked(w,ef_dmul(w,i,w->v[a].slope),i);
      ef_link(w,i,w->v[a].root,ef_dmul(w,minus,f));
      return;
    case EF_INTPOW:
      f = ef_dmul(w,b,ef_intpow(w,a,(int)w->v[b].real - 1));
      break;
    case EF_SQRT:
    case EF_SQRT_D2:
      f = ef_dmul(w,ef_const(w,0.5),ef_op(w,EF_INV_D,i,0,0));
      if ( w->v[w->v[a].root].op == EF_COORD ) break;
      /* For a length sqrt(x^2+y^2) these are quotients, often there already. */
      f = ef_dmul(w,f,w->v[a].slope);
      for ( k = 0 ; k < w->pcount ; k++ )
        w->grad[i][k] = ef_dmul(w,f,w->grad[w->v[a].root][k]);
      ef_link(w,i,i,one);
      return;
    case EF_ABS: f = ef_op(w,EF_ABS_DX,a,0,0); break;
    case EF_EXP: f = i; break;
    case EF_LOG: f = ef_op(w,EF_INV_D,a,0,0); break;
    case EF_SIN: f = ef_op(w,EF_COS,a,0,0); break;
    case EF_COS: f = ef_dmul(w,minus,ef_op(w,EF_SIN,a,0,0)); break;
    case EF_TAN: f = ef_op(w,EF_ADD,one,ef_op(w,EF_MUL,i,i,0),0); break;
    case EF_ATAN:
      f = ef_op(w,EF_INV,ef_op(w,EF_ADD,one,ef_op(w,EF_MUL,a,a,0),0),0,0);
      break;
    case EF_ASIN_D:
    case EF_ACOS_D:
    case EF_ATANH:
      f = ef_op(w,EF_ONE_SQR,a,0,0);
      if ( op != EF_ATANH ) f = ef_op(w,EF_SQRT,f,0,0);
      f = ef_op(w,EF_INV,f,0,0);
      if ( op == EF_ACOS_D ) f = ef_dmul(w,minus,f);
      break;
    case EF_SINH: f = ef_op(w,EF_COSH,a,0,0); break;
    case EF_COSH: f = ef_op(w,EF_SINH,a,0,0); break;
    case EF_TANH: f = ef_op(w,EF_TANH_DX,a,0,0); break;
    case EF_ASINH: f = ef_op(w,EF_ASINH_DX,a,0,0); break;
    case EF_ONE_SQR: f = ef_dmul(w,ef_const(w,-2.0),a); break;
    case EF_TANH_DX:
      f = ef_dmul(w,ef_const(w,-2.0),ef_dmul(w,ef_op(w,EF_TANH,a,0,0),i));
      break;
    case EF_ASINH_DX:
      /* a first: for a large a the cube alone would underflow */
      f = ef_op(w,EF_MUL,ef_op(w,EF_MUL,ef_op(w,EF_MUL,a,i,0),i,0),i,0);
      f = ef_dmul(w,minus,f);
      break;
    case EF_ACOSH_D:
      f = ef_op(w,EF_ACOSH_DX,a,0,0);
      break;
    case EF_ACOSH_DX:  /* -a*i^3 */
      f = ef_dmul(w,ef_dmul(w,a,i),ef_dmul(w,i,w->v[a].slope));
      f = ef_dmul_checked(w,f,i);
      ef_link(w,i,w->v[a].root,ef_dmul(w,minus,f));
      return;
    default: /* no rule: refuse the formula */
      w->full = 1;
      return;
  }
  ef_link(w,i,w->v[a].root,ef_dmul(w,f,w->v[a].slope));
} /* end ef_gradient() */

/*****************************************************************
*
*  function: ef_mark()
*
*  purpose:  Marks the values that the outputs need, by reg = 0; the others
*            get reg = -1.
*/

static void ef_mark(
  struct ef_build *w,
  int *out,
  int n
)
{ int i;

  for ( i = 0 ; i < w->count ; i++ ) w->v[i].reg = -1;
  for ( i = 0 ; i < n ; i++ ) w->v[out[i]].reg = 0;
  for ( i = w->count-1 ; i >= 0 ; i-- )
  { struct ef_value *v = w->v + i;
    int operands = ef_operands(v->op);
    if ( v->reg < 0 ) continue;
    if ( operands > 0 ) w->v[v->a].reg = 0;
    if ( operands > 1 ) w->v[v->b].reg = 0;
    if ( operands > 2 ) w->v[v->c].reg = 0;
  }
} /* end ef_mark() */

/*****************************************************************
*
*  function: ef_registers()
*
*  purpose:  Gives the marked values their registers and fills the tape's
*            instructions.  Constants and coordinates come first and keep
*            their registers.  An instruction takes the lowest register whose
*            value is not needed after it, which can be one of its operands.
*            Returns 0 if there are not enough registers.
*/

static int ef_registers(
  struct ef_build *w,
  struct ef_tape *t,
  int *out,
  int nout
)
{ int last[EF_MAXREGS];  /* last user of the value in each register */
  int *user;             /* last user of each value */
  int i,k,pass,reg = 0;
  struct ef_instr *p = t->instr;

  user = (int *)my_list_calloc(w->count,sizeof(int),ETERNAL_BLOCK);
  for ( i = 0 ; i < w->count ; i++ )
  { struct ef_value *v = w->v + i;
    int operands = ef_operands(v->op);
    if ( v->reg < 0 ) continue;
    if ( operands > 0 ) user[v->a] = i;
    if ( operands > 1 ) user[v->b] = i;
    if ( operands > 2 ) user[v->c] = i;
  }
  for ( i = 0 ; i < nout ; i++ ) user[out[i]] = EF_MAXVALUES;

  for ( pass = EF_CONST ; pass <= EF_COORD ; pass++ )
    for ( i = 0 ; i < w->count ; i++ )
    { struct ef_value *v = w->v + i;
      if ( v->reg < 0 || v->op != pass ) continue;
      if ( reg >= EF_MAXREGS ) goto failed;
      if ( pass == EF_CONST ) t->consts[reg] = v->real;
      else t->coords[reg - t->nconst] = v->a;
      last[reg] = EF_MAXVALUES;
      v->reg = reg++;
    }
  for ( i = 0 ; i < w->count ; i++ )
  { struct ef_value *v = w->v + i;
    int operands = ef_operands(v->op);
    if ( v->reg < 0 || operands == 0 ) continue;
    for ( k = t->nconst + t->ncoord ; k < reg && last[k] > i ; k++ ) ;
    if ( k >= EF_MAXREGS ) goto failed;
    if ( k == reg ) reg++;
    p->op = (unsigned short)v->op;
    p->dst = (unsigned short)k;
    p->a = (unsigned short)w->v[v->a].reg;
    p->b = (unsigned short)(operands > 1 ? w->v[v->b].reg : 0);
    p->c = (unsigned short)(operands > 2 ? w->v[v->c].reg : 0);
    p++;
    last[k] = user[i];
    v->reg = k;
  }
  list_free((char *)user,ETERNAL_BLOCK);
  return 1;

failed:
  list_free((char *)user,ETERNAL_BLOCK);
  return 0;
} /* end ef_registers() */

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
  int *out;     /* values, then first derivatives, then second derivatives */
  int *second;  /* the part with second derivatives */
  int i,j,k,m,nout,size;

  *t = NULL;
  ef_refused_node = 0;
  if ( n < 1 || pcount < 0 || order < 0 || order > EF_MAXORDER ) return 0;
  /* This is also the limit of eval_all() and eval_second(), errors 7009, 1009. */
  if ( order > 0 && pcount > EF_MAXPARAMS ) return 0;
  /* Only single formulas have more arguments than this; see EF_MAXOUT. */
  if ( order > 0 && pcount > 2*MAXCOORD &&
       (n > 1 || 1+pcount+pcount*pcount > EF_MAXOUT) ) return 0;

  /* Blocks that a reload does not free, so that the owner always can. */
  w = (struct ef_build *)my_list_calloc(1,sizeof(struct ef_build),ETERNAL_BLOCK);
  w->order = order;
  w->pcount = pcount;
  nout = n;
  if ( order > 0 ) nout += n*pcount;
  if ( order > 1 ) nout += n*(pcount*(pcount+1)/2);
  out = (int *)my_list_calloc(nout,sizeof(int),ETERNAL_BLOCK);
  second = out + n + n*pcount;
  for ( i = 0 ; i < n ; i++ )
    if ( (out[i] = ef_formula(w,ex[i])) < 0 ) goto failed;
  if ( order > 0 )
  { int values = w->count;
    for ( i = 0 ; i < values ; i++ ) ef_gradient(w,i);
    for ( i = 0 ; i < n ; i++ )
      for ( k = 0 ; k < pcount ; k++ )
        out[n+i*pcount+k] = ef_partial(w,out[i],k);
    if ( order > 1 && !w->full )
    { /* The first derivatives are values too.  Those they need get their
         gradients in the same way. */
      int slopes = w->count;
      ef_mark(w,out,n+n*pcount);
      for ( i = values ; i < slopes ; i++ )
        if ( w->v[i].reg >= 0 ) ef_gradient(w,i);
      for ( i = m = 0 ; i < n ; i++ )
        for ( k = 0 ; k < pcount ; k++ )
          for ( j = k ; j < pcount ; j++ )
            second[m++] = ef_partial(w,out[n+i*pcount+k],j);
    }
    if ( w->full ) goto failed;
  }
  ef_mark(w,out,nout);

  tape = (struct ef_tape *)my_list_calloc(1,sizeof(struct ef_tape),ETERNAL_BLOCK);
  *t = tape;
  tape->nform = n;
  tape->pcount = pcount;
  tape->order = order;
  tape->out = out;
  for ( i = 0 ; i < w->count ; i++ )
    if ( w->v[i].reg >= 0 )
      switch ( w->v[i].op )
      { case EF_CONST: tape->nconst++; break;
        case EF_COORD: tape->ncoord++; break;
        default: tape->ninstr++;
      }

  size = tape->nconst > 0 ? tape->nconst : 1;
  tape->consts = (REAL *)my_list_calloc(size,sizeof(REAL),ETERNAL_BLOCK);
  size = tape->ncoord > 0 ? tape->ncoord : 1;
  tape->coords = (int *)my_list_calloc(size,sizeof(int),ETERNAL_BLOCK);
  size = tape->ninstr > 0 ? tape->ninstr : 1;
  tape->used = (int *)my_list_calloc(n,sizeof(int),ETERNAL_BLOCK);
  for ( i = 0 ; i < n ; i++ )
    if ( !IS_REAL(out[i],0.0) ) tape->used[tape->nused++] = i;
  tape->instr = (struct ef_instr *)my_list_calloc(size,sizeof(struct ef_instr),ETERNAL_BLOCK);
  if ( !ef_registers(w,tape,out,nout) ) goto failed;

  if ( order > 0 )
  { tape->slope = (int *)my_list_calloc(2*n*pcount+1,sizeof(int),ETERNAL_BLOCK);
    for ( i = 0 ; i < n*pcount ; i++ )
      if ( !IS_REAL(out[n+i],0.0) )
      { tape->slope[2*tape->nslope] = w->v[out[n+i]].reg;
        tape->slope[2*tape->nslope+1] = i;
        tape->nslope++;
      }
  }
  if ( order > 1 )
  { tape->curve = (int *)my_list_calloc(3*(nout-n-n*pcount)+1,sizeof(int),ETERNAL_BLOCK);
    for ( i = m = 0 ; i < n ; i++ )
      for ( k = 0 ; k < pcount ; k++ )
        for ( j = k ; j < pcount ; j++, m++ )
          if ( !IS_REAL(second[m],0.0) )
          { int *c = tape->curve + 3*tape->ncurve++;
            c[0] = w->v[second[m]].reg;
            c[1] = (i*pcount+k)*pcount+j;
            c[2] = (i*pcount+j)*pcount+k;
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
*  function: ef_shake()
*
*  purpose:  Changes a number by the relative tolerance of check mode, up or
*            down by a fixed pattern.  Numbers that a test gives, and other
*            small integers, are exact and stay.
*/

static void ef_shake(
  int *pattern,
  REAL *x
)
{ *pattern = (int)((*pattern*1103515245u + 12345u) & 0x7fffffffu) | 1;
  if ( fabs(*x) <= 16.0 && *x == floor(*x) ) return;
  *x *= (*pattern & 0x10000) ? 1 + EF_TOLERANCE : 1 - EF_TOLERANCE;
} /* end ef_shake() */

/*****************************************************************
*
*  function: ef_run()
*
*  purpose:  Values of the formulas at x, and their derivatives unless df or
*            d2f is NULL.  Returns 0, with nothing set, when the trees have to
*            be evaluated instead, or if the tape has no such derivatives.
*/

static EF_INLINE int ef_run_any(
  int shake,    /* 0, or the pattern of a disturbance of every operation */
  const struct ef_tape *t,
  const REAL *x,
  REAL *f,      /* one value for each formula */
  REAL *df,     /* derivatives, pcount for each formula */
  REAL *d2f     /* second derivatives, pcount*pcount for each formula */
)
{ REAL r[EF_MAXREGS];
  const struct ef_instr *p = t->instr;
  const struct ef_instr *end = p + t->ninstr;
  const int *slope = t->slope, *curve = t->curve;
  REAL bad = 0.0;  /* NaN if a result is not finite */
  int i;

  if ( (df && t->order < 1) || (d2f && t->order < 2) ) return 0;
  for ( i = 0 ; i < t->nconst ; i++ ) r[i] = t->consts[i];
  if ( shake )
    for ( i = 0 ; i < t->nconst ; i++ ) ef_shake(&shake,r+i);
  for ( i = 0 ; i < t->ncoord ; i++ ) r[t->nconst+i] = x[t->coords[i]];
  for ( ; p < end ; p++ )
  { r[p->dst] = ef_apply(p->op,r[p->a],r[p->b],r[p->c]);
    if ( shake ) ef_shake(&shake,r+p->dst);
  }

  for ( i = 0 ; i < t->nform ; i++ ) bad += 0.0*r[t->out[i]];
  if ( df )
    for ( i = 0 ; i < t->nslope ; i++ ) bad += 0.0*r[slope[2*i]];
  if ( d2f )
    for ( i = 0 ; i < t->ncurve ; i++ ) bad += 0.0*r[curve[3*i]];
  if ( bad != 0.0 ) return 0;
  for ( i = 0 ; i < t->nform ; i++ ) f[i] = r[t->out[i]];
  if ( df )
  { for ( i = 0 ; i < t->nform*t->pcount ; i++ ) df[i] = 0.0;
    for ( i = 0 ; i < t->nslope ; i++ ) df[slope[2*i+1]] = r[slope[2*i]];
  }
  if ( d2f )
  { for ( i = 0 ; i < t->nform*t->pcount*t->pcount ; i++ ) d2f[i] = 0.0;
    for ( i = 0 ; i < t->ncurve ; i++ )
      d2f[curve[3*i+1]] = d2f[curve[3*i+2]] = r[curve[3*i]];
  }
  return 1;
} /* end ef_run_any() */

int ef_run(
  const struct ef_tape *t,
  const REAL *x,
  REAL *f,
  REAL *df,
  REAL *d2f
)
{ return ef_run_any(0,t,x,f,df,d2f);
} /* end ef_run() */

/*****************************************************************
*
*  function: ef_pairs()
*
*  purpose:  One operation of ef_run_many() on two points at a time, with the
*            bits of ef_apply().  Returns 0 if the operation has no such form.
*            An odd n takes one number more, which ef_run_many() has set.
*/

#if defined(__GNUC__) && defined(__SSE2__) && !defined(LONGDOUBLE) && \
    !defined(FLOAT) && !defined(FLOAT128)
#define EF_ALIGN __attribute__((aligned(16)))
typedef REAL ef_pair __attribute__((vector_size(16),may_alias));
typedef long long ef_bits __attribute__((vector_size(16),may_alias));

static EF_INLINE int ef_pairs(
  int op,
  REAL *dst,
  const REAL *x, const REAL *y,
  int n
)
{ ef_pair *d = (ef_pair *)dst;
  const ef_pair *a = (const ef_pair *)x, *b = (const ef_pair *)y;
  const ef_pair one = {1.0,1.0}, zero = {0.0,0.0};
  const ef_pair small = {1e-290,1e-290}, minus = {-0.0,-0.0};
  int i,k,m = (n+1)/2;

  /* A mask of ones is a NaN. */
#define EACH(value) { for ( i = 0 ; i < m ; i++ ) d[i] = value; return 1; }
#define NAN_IF(mask,value) ((ef_pair)((ef_bits)(value) | (ef_bits)(mask)))
  switch ( op )
  { case EF_ADD: EACH(a[i] + b[i])
    case EF_SUB: EACH(a[i] - b[i])
    case EF_MUL: EACH(a[i]*b[i])
    case EF_NEG: EACH(-a[i])
    case EF_DIV: EACH(NAN_IF(b[i] == zero,a[i]/b[i]))
    case EF_INV: EACH(NAN_IF(a[i] == zero,one/a[i]))
    case EF_INV_D: EACH((ef_pair)((ef_bits)(one/a[i]) & (ef_bits)(a[i] != zero)))
    case EF_ONE_SQR: EACH((one - a[i])*(one + a[i]))
    case EF_INTPOW:
      for ( i = 0 ; i < m ; i++ )
      { ef_pair base = a[i], power = base;
        for ( k = (int)y[0] ; k > 1 ; k-- ) power *= base;
        d[i] = power;
      }
      return 1;
    case EF_MUL_D:
      for ( i = 0 ; i < m ; i++ )
      { ef_pair product = a[i]*b[i];
        ef_pair size = (ef_pair)((ef_bits)product & ~(ef_bits)minus);
        d[i] = NAN_IF((size < small) & (a[i] != zero) & (b[i] != zero),product);
      }
      return 1;
    case EF_SQRT:
      for ( i = 0 ; i < n ; i++ ) if ( x[i] < 0.0 ) return 0;
      /* fall through */
    case EF_SQRT_D2: EACH(__builtin_ia32_sqrtpd(a[i]))
  }
#undef EACH
#undef NAN_IF
  return 0;
} /* end ef_pairs() */
#else
#define EF_ALIGN
#define ef_pairs(op,d,a,b,n) 0
#endif

/*****************************************************************
*
*  function: ef_steps()
*
*  purpose:  The instructions of a tape at n points, each operation for all
*            points before the next one.  Register i is at r + i*width.
*/

static EF_INLINE void ef_steps(
  const struct ef_tape *t,
  REAL *r,
  int width,
  int n
)
{ const struct ef_instr *p = t->instr;
  const struct ef_instr *end = p + t->ninstr;
  int m;

  for ( ; p < end ; p++ )
  { REAL *d = r + p->dst*width;
    const REAL *a = r + p->a*width, *b = r + p->b*width, *c = r + p->c*width;
    if ( ef_pairs(p->op,d,a,b,n) ) continue;
    for ( m = 0 ; m < n ; m++ ) d[m] = ef_apply(p->op,a[m],b[m],c[m]);
    if ( n & 1 ) d[n] = d[n-1];
  }
} /* end ef_steps() */

/*****************************************************************
*
*  function: ef_run_many()
*
*  purpose:  ef_run() at n points, at most EF_POINTS: each operation is done
*            for all points before the next one.  The results of a point follow
*            those of the point before it.  Returns 0 if one point fails.
*/

int ef_run_many(
  const struct ef_tape *t,
  REAL **x,
  int n,
  REAL *f,
  REAL *df,
  REAL *d2f
)
{ REAL r[EF_MAXREGS][EF_POINTS] EF_ALIGN;
  int slopes = t->nform*t->pcount;       /* for each point */
  int curves = slopes*t->pcount;
  int even = (n+1) & ~1;
  REAL bad = 0.0;
  int i,m;

  if ( n < 1 || n > EF_POINTS ) return 0;
  if ( (df && t->order < 1) || (d2f && t->order < 2) ) return 0;
  for ( i = 0 ; i < t->nconst ; i++ )
    for ( m = 0 ; m < even ; m++ ) r[i][m] = t->consts[i];
  for ( i = 0 ; i < t->ncoord ; i++ )
  { REAL *c = r[t->nconst+i];
    for ( m = 0 ; m < n ; m++ ) c[m] = x[m][t->coords[i]];
    if ( n < even ) c[n] = c[n-1];
  }
  ef_steps(t,r[0],EF_POINTS,n);

  for ( i = 0 ; i < t->nform ; i++ )
  { const REAL *v = r[t->out[i]];
    for ( m = 0 ; m < n ; m++ ) { f[m*t->nform+i] = v[m]; bad += 0.0*v[m]; }
  }
  if ( df )
  { for ( i = 0 ; i < n*slopes ; i++ ) df[i] = 0.0;
    for ( i = 0 ; i < t->nslope ; i++ )
    { const REAL *v = r[t->slope[2*i]];
      REAL *to = df + t->slope[2*i+1];
      for ( m = 0 ; m < n ; m++ ) { to[m*slopes] = v[m]; bad += 0.0*v[m]; }
    }
  }
  if ( d2f )
  { for ( i = 0 ; i < n*curves ; i++ ) d2f[i] = 0.0;
    for ( i = 0 ; i < t->ncurve ; i++ )
    { const REAL *v = r[t->curve[3*i]];
      REAL *to = d2f + t->curve[3*i+1], *mirror = d2f + t->curve[3*i+2];
      for ( m = 0 ; m < n ; m++ )
      { to[m*curves] = mirror[m*curves] = v[m];
        bad += 0.0*v[m];
      }
    }
  }
  return bad == 0.0;
} /* end ef_run_many() */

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
  if ( t->slope ) list_free((char *)t->slope,ETERNAL_BLOCK);
  if ( t->curve ) list_free((char *)t->curve,ETERNAL_BLOCK);
  if ( t->used ) list_free((char *)t->used,ETERNAL_BLOCK);
  if ( t->out ) list_free((char *)t->out,ETERNAL_BLOCK);
  list_free((char *)t,ETERNAL_BLOCK);
} /* end ef_free() */

/*****************************************************************
*
*  function: ef_length()
*
*  purpose:  Number of instructions in a tape, for scripts/formula-check.py.
*/

int ef_length(
  const struct ef_tape *t
)
{ return t->ninstr;
} /* end ef_length() */

/*****************************************************************
*
*  The tapes of the model's formulas
*/

#define EF_TREE  0
#define EF_FAST  1
#define EF_CHECK 2
#if EF_BLOCK_WORK < EF_MAXREGS*QBLOCK+2 || QBLOCK % 2
#error EF_BLOCK_WORK is too small, or QBLOCK is odd
#endif
#define EF_WORTH 200    /* evaluations from the tree before a tape is made */
#define EF_ORDERS (EF_MAXORDER+1)
#define EF_KEPT 2       /* tapes for each order */

struct ef_slot
{ struct ef_tape *tape;
  int pcount;
  REAL grav;
  REAL *values;         /* of the globals */
};

struct ef_entry
{ struct treenode *key; /* first node of the tree, or NULL if not in use */
  int nform;            /* above 1 for a group */
  struct treenode *keys[MAXCOORD]; /* the trees; keys[0] is key */
  int group;            /* entry of the group that the tree is in, or 0 */
  int plain;            /* 1 if it can be compiled, -1 if not, 0 if unknown */
  int nglobals;
  int *globals;         /* name of each global variable in the formula */
  int refused[EF_ORDERS];
  int misses[EF_ORDERS]; /* evaluations without a tape */
  int pcount[EF_ORDERS]; /* at the last one */
  int recent[EF_ORDERS]; /* slot used last */
  int pass[EF_ORDERS];   /* in which the last tape was made */
  int made[EF_ORDERS];   /* tapes made in that pass */
  struct ef_slot slot[EF_ORDERS][EF_KEPT];
};

int ef_entries;    /* entries in the table, also the unused ones; 0 if no tapes */
int ef_unscanned;  /* whether a formula was parsed since the last ef_scan() */
static int ef_mode = EF_FAST;
static int ef_room;
static struct ef_entry *ef_table;  /* entry 0 is not used */
static int ef_pass;                /* number of the present pass */
static int ef_wanted;              /* whether ef_ready() may have to compile */
static long ef_missed;             /* evaluations without a tape, of all formulas */
static int ef_unlisted;            /* whether a formula of the model has no entry */

#ifdef __GNUC__
#define EF_COUNT(n,k) __atomic_add_fetch(&(n),(k),__ATOMIC_RELAXED)
#define EF_SET(n,v) __atomic_store_n(&(n),v,__ATOMIC_RELAXED)
#define EF_GET(n)   __atomic_load_n(&(n),__ATOMIC_RELAXED)
#else
#define EF_COUNT(n,k) ((n) += (k))
#define EF_SET(n,v) ((n) = (v))
#define EF_GET(n)   (n)
#endif

/* The formulas of constraints at the last point where project_v_constr()
   asked for them, for each vertex.  A tape and a point settle the results, so
   these stay right whatever happens to the vertex. */
#define EF_HELD 2
struct ef_held
{ REAL x[MAXCOORD];
  int next;                /* place for the next formula */
  long serial[EF_HELD];    /* of its tape, or 0 */
  REAL f[EF_HELD];
  REAL df[EF_HELD][MAXCOORD];
};

static struct ef_held *ef_held;    /* by the ordinal of the vertex */
static int ef_held_room;
static int ef_held_wanted;         /* a vertex had no place */

#define EF_GRAV (web.gravflag ? web.grav_const : 0.0)

/*****************************************************************
*
*  function: ef_init()
*
*  purpose:  Reads EVOLVER_FORMULAS.  Called once at startup.
*/

void ef_init(void)
{ char *mode = getenv("EVOLVER_FORMULAS");

  ef_mode = EF_FAST;
#ifdef PROF_EVALS
  ef_mode = EF_TREE;  /* it counts and times the walks of each tree */
#else
  if ( (mode == NULL) || (mode[0] == '\0') || (strcmp(mode,"fast") == 0) ) return;
  if ( strcmp(mode,"tree") == 0 ) ef_mode = EF_TREE;
  else if ( strcmp(mode,"check") == 0 ) ef_mode = EF_CHECK;
  else fprintf(stderr,"EVOLVER_FORMULAS must be tree, fast or check; using fast.\n");
#endif
} /* end ef_init() */

/*****************************************************************
*
*  functions: ef_drop(), ef_drop_all()
*
*  purpose:  Forget the tapes of a tree that is about to be freed, or of all
*            trees when the model goes.  ef_drop_all() does not look at the
*            trees.  A group goes with the first of its trees.
*/

static void ef_clear(
  struct ef_entry *e
)
{ int i,k;

  for ( i = 0 ; i < EF_ORDERS ; i++ )
    for ( k = 0 ; k < EF_KEPT ; k++ )
    { ef_free(e->slot[i][k].tape);
      if ( e->slot[i][k].values )
        list_free((char *)e->slot[i][k].values,ETERNAL_BLOCK);
    }
  if ( e->globals ) list_free((char *)e->globals,ETERNAL_BLOCK);
  memset((char *)e,0,sizeof(struct ef_entry));
} /* end ef_clear() */

void ef_drop(
  struct expnode *ex
)
{ int n,group,i;

  if ( ef_entries == 0 || ex == NULL || ex->start == NULL ) return;
  n = ex->start[1].op1.intval;
  if ( n <= 0 || n >= ef_entries || ef_table[n].key != ex->start ) return;
  /* The number of a group that has gone may belong to another entry now. */
  group = ef_table[n].group;
  if ( group && ef_table[group].nform > 1 )
    for ( i = 0 ; i < ef_table[group].nform ; i++ )
      if ( ef_table[group].keys[i] == ex->start )
      { ef_clear(ef_table+group);
        break;
      }
  ef_clear(ef_table+n);
} /* end ef_drop() */

void ef_drop_all(void)
{ int n;

  for ( n = 1 ; n < ef_entries ; n++ ) ef_clear(ef_table+n);
  ef_entries = 0;
  ef_unscanned = 0;
  ef_wanted = 0;
  if ( ef_held ) list_free((char *)ef_held,ETERNAL_BLOCK);
  ef_held = NULL;
  ef_held_room = ef_held_wanted = 0;
} /* end ef_drop_all() */

/*****************************************************************
*
*  function: ef_new_entry()
*
*  purpose:  Number of an entry that is not in use.  The table may move.
*/

static int ef_new_entry(void)
{ int n;

  for ( n = 1 ; n < ef_entries ; n++ )
    if ( ef_table[n].key == NULL ) return n;
  if ( ef_entries == 0 ) ef_entries = n = 1;
  if ( n >= ef_room )
  { int room = 2*ef_room + 32;
    struct ef_entry *table = (struct ef_entry *)
      my_list_calloc(room,sizeof(struct ef_entry),ETERNAL_BLOCK);
    if ( ef_table )
    { memcpy((char *)table,(char *)ef_table,ef_room*sizeof(struct ef_entry));
      list_free((char *)ef_table,ETERNAL_BLOCK);
    }
    ef_table = table;
    ef_room = room;
  }
  ef_entries = n+1;
  return n;
} /* end ef_new_entry() */

/*****************************************************************
*
*  function: ef_request()
*
*  purpose:  Makes an entry for the formula of a model, if it has none.
*/

static void ef_add_global(
  struct ef_entry *e,
  int name
)
{ int i;

  for ( i = 0 ; i < e->nglobals ; i++ )
    if ( e->globals[i] == name ) return;
  e->globals[e->nglobals++] = name;
} /* end ef_add_global() */

static void ef_request(
  struct expnode *ex
)
{ struct treenode *node;
  struct ef_entry *e;
  int n,count;

  if ( ex == NULL || ex->start == NULL ) return;
  if ( !(ex->flag & USERCOPY) || ex->start[1].type != SETUP_FRAME_NODE )
  { ef_unlisted = 1;
    return;
  }
  n = ex->start[1].op1.intval;
  if ( n > 0 && n < ef_entries && ef_table[n].key == ex->start ) return;

  for ( node = ex->start+2, count = 0 ; node->type != FINISHED_NODE ; node++ )
    if ( node->type == PUSHGLOBAL_NODE || node->type == PUSH_PERM_GLOBAL_NODE )
    { if ( (node->op1.name_id & ~GLOBMASK) == LOCALVAR )
      { ef_unlisted = 1;
        return;
      }
      count++;
    }

  n = ef_new_entry();
  e = ef_table + n;
  if ( count )
    e->globals = (int *)my_list_calloc(count,sizeof(int),ETERNAL_BLOCK);
  for ( node = ex->start+2 ; node->type != FINISHED_NODE ; node++ )
    if ( node->type == PUSHGLOBAL_NODE || node->type == PUSH_PERM_GLOBAL_NODE )
      ef_add_global(e,node->op1.name_id);
  e->nform = 1;
  e->key = e->keys[0] = ex->start;
  ex->start[1].op1.intval = n;
} /* end ef_request() */

/*****************************************************************
*
*  function: ef_group_of(), ef_request_group()
*
*  purpose:  The entry for n formulas together, or NULL; and making it if each
*            formula has an entry.
*/

static EF_INLINE struct ef_entry *ef_group_of(
  struct expnode **ex,
  int n
)
{ struct ef_entry *e;
  int i,k;

  if ( ex[0] == NULL || ex[0]->start == NULL ) return NULL;
  k = ex[0]->start[1].op1.intval;
  if ( k <= 0 || k >= ef_entries || ef_table[k].key != ex[0]->start ) return NULL;
  if ( n == 1 ) return ef_table + k;
  if ( ef_table[k].group == 0 ) return NULL;
  e = ef_table + ef_table[k].group;
  if ( e->nform != n ) return NULL;
  for ( i = 0 ; i < n ; i++ )
    if ( ex[i] == NULL || e->keys[i] != ex[i]->start ) return NULL;
  return e;
} /* end ef_group_of() */

static void ef_request_group(
  struct expnode **ex,
  int n
)
{ struct ef_entry *e;
  int i,j,group,count = 0;

  if ( n < 2 || n > MAXCOORD || ef_entries == 0 ) return;
  for ( i = 0 ; i < n ; i++ )
  { struct ef_entry *part;
    if ( (part = ef_group_of(ex+i,1)) == NULL ) return;
    count += part->nglobals;
  }
  if ( ef_group_of(ex,n) ) return;

  group = ef_new_entry();
  e = ef_table + group;
  if ( count )
    e->globals = (int *)my_list_calloc(count,sizeof(int),ETERNAL_BLOCK);
  for ( i = 0 ; i < n ; i++ )
  { struct ef_entry *part = ef_group_of(ex+i,1);
    for ( j = 0 ; j < part->nglobals ; j++ ) ef_add_global(e,part->globals[j]);
    part->group = group;
    e->keys[i] = ex[i]->start;
  }
  e->nform = n;
  e->key = e->keys[0];
} /* end ef_request_group() */

/*****************************************************************
*
*  function: ef_scan()
*
*  purpose:  Requests tapes for all formulas of the model.
*/

static void ef_scan(void)
{ int i,j;

  ef_unscanned = 0;
  ef_unlisted = 0;
  for ( i = 0 ; i < web.maxcon ; i++ )
  { struct constraint *con = GETCONSTR(i);
    if ( !(con->attr & IN_USE) ) continue;
    ef_request(con->formula);
    for ( j = 0 ; j < MAXCONCOMP ; j++ )
    { ef_request(con->envect[j]);
      ef_request(con->convect[j]);
    }
    if ( con->compcount == SDIM ) ef_request_group(con->convect,SDIM);
  }
  for ( i = 0 ; i < web.bdrymax ; i++ )
  { struct boundary *bdry = web.boundaries + i;
    if ( !(bdry->attr & IN_USE) ) continue;
    for ( j = 0 ; j < MAXCOORD ; j++ )
    { ef_request(bdry->coordf[j]);
      ef_request(bdry->envect[j]);
      ef_request(bdry->convect[j]);
    }
  }
  for ( i = LOW_INST ; i < meth_inst_count ; i++ )
  { struct method_instance *mi = METH_INSTANCE(i);
    if ( mi->flags & Q_DELETED ) continue;
    for ( j = 0 ; j < MAXMEXPR ; j++ ) ef_request(mi->expr[j]);
    if ( basic_gen_methods[mi->gen_method].spec_flags & SPEC_VECTOR )
      ef_request_group(mi->expr,SDIM);
  }
  if ( web.metric_flag )
    for ( i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ )
        if ( !web.conformal_flag || (i == 0 && j == 0) )
          ef_request(&web.metric[i][j]);
  if ( mobility_tensor_flag )
  { for ( i = 0 ; i < SDIM ; i++ )
      for ( j = 0 ; j < SDIM ; j++ ) ef_request(&mobility_tensor[i][j]);
  }
  else if ( mobility_flag ) ef_request(&mobility_formula);
} /* end ef_scan() */

/*****************************************************************
*
*  function: ef_find()
*
*  purpose:  The tape for the present values of the globals, or NULL.
*/

static EF_INLINE int ef_fits(
  const struct ef_entry *e,
  const struct ef_slot *s,
  int order,
  int pcount
)
{ REAL now;
  int i;

  if ( s->tape == NULL || s->pcount != pcount || s->grav != EF_GRAV ) return 0;
  for ( i = 0 ; i < e->nglobals ; i++ )
    if ( !ef_global(e->globals[i],order,&now) || now != s->values[i] ) return 0;
  return 1;
} /* end ef_fits() */

static EF_INLINE struct ef_tape *ef_find(
  struct ef_entry *e,
  int order,
  int pcount
)
{ int k = EF_GET(e->recent[order]);

  if ( ef_fits(e,&e->slot[order][k],order,pcount) ) return e->slot[order][k].tape;
  if ( !ef_fits(e,&e->slot[order][1-k],order,pcount) ) return NULL;
  EF_SET(e->recent[order],1-k);
  return e->slot[order][1-k].tape;
} /* end ef_find() */

/*****************************************************************
*
*  function: ef_make()
*
*  purpose:  Compiles a formula for the present values of the globals.  Not
*            to be called while other threads evaluate formulas.
*/

static void ef_make(
  struct ef_entry *e,
  int order
)
{ struct expnode ex[MAXCOORD];
  struct expnode *list[MAXCOORD];
  struct ef_tape *tape;
  struct ef_slot *s;
  static long serial;
  int i,k;

  memset((char *)ex,0,sizeof(ex));
  for ( i = 0 ; i < e->nform ; i++ )
  { ex[i].start = e->keys[i];
    list[i] = ex + i;
  }
  e->misses[order] = 0;
  if ( e->pass[order] != ef_pass ) e->made[order] = 0;
  e->pass[order] = ef_pass;
  e->made[order]++;
  if ( !ef_compile(list,e->nform,e->pcount[order],order,&tape) )
  { e->refused[order] = 1;
    return;
  }
  k = e->slot[order][0].tape ? 1 - e->recent[order] : 0;
  s = &e->slot[order][k];
  ef_free(s->tape);
  s->tape = NULL;
  if ( e->nglobals && s->values == NULL )
    s->values = (REAL *)my_list_calloc(e->nglobals,sizeof(REAL),ETERNAL_BLOCK);
  /* ef_compile() has accepted these globals */
  for ( i = 0 ; i < e->nglobals ; i++ )
    ef_global(e->globals[i],order,s->values+i);
  s->pcount = e->pcount[order];
  s->grav = EF_GRAV;
  tape->serial = ++serial;
  s->tape = tape;
  e->recent[order] = k;
} /* end ef_make() */

/*****************************************************************
*
*  function: ef_state()
*
*  purpose:  Writes gravity and the global variables in the formulas of the
*            model to the list and returns their number.  With these the same,
*            the formulas give the same values at the same points.  Returns -1
*            if that is not sure: every formula has to be one that can be
*            compiled, which also means that it has no side effects.
*            Only counts them if the list is NULL.  For the thread that runs
*            commands, after ef_ready().
*/

int ef_state(
  REAL *list
)
{ int n,i;
  int count = 1;

  if ( ef_mode == EF_TREE || ef_unscanned || ef_unlisted ) return -1;
  if ( list ) list[0] = EF_GRAV;
  for ( n = 1 ; n < ef_entries ; n++ )
  { struct ef_entry *e = ef_table + n;
    if ( e->key == NULL || e->nform > 1 ) continue;
    if ( e->plain == 0 )
    { struct expnode ex;
      struct expnode *formula = &ex;
      struct ef_tape *tape;
      memset((char *)&ex,0,sizeof(ex));
      ex.start = e->key;
      e->plain = ef_compile(&formula,1,0,0,&tape) ? 1 : -1;
      ef_free(tape);
    }
    if ( e->plain < 0 ) return -1;
    if ( list == NULL ) count += e->nglobals;
    else
      for ( i = 0 ; i < e->nglobals ; i++, count++ )
        if ( !ef_global(e->globals[i],0,list+count) ) return -1;
  }
  return count;
} /* end ef_state() */

/*****************************************************************
*
*  function: ef_ready()
*
*  purpose:  To be called by the thread that runs commands, before a pass.
*            Finds new formulas, and makes the tapes that worker threads
*            missed and the room that ef_eval_at() wanted.
*/

void ef_ready(void)
{ int n,i,j,pass;

  if ( ef_mode == EF_TREE ) return;
  if ( ef_unscanned ) ef_scan();
  ef_pass++;
  if ( ef_held_wanted )
  { ef_held_wanted = 0;
    if ( web.skel[VERTEX].maxcount > ef_held_room )
    { if ( ef_held ) list_free((char *)ef_held,ETERNAL_BLOCK);
      ef_held_room = web.skel[VERTEX].maxcount;
      ef_held = (struct ef_held *)
        my_list_calloc(ef_held_room,sizeof(struct ef_held),ETERNAL_BLOCK);
    }
  }
  if ( !ef_wanted ) return;
  ef_wanted = 0;
  for ( pass = 0 ; pass < 2 ; pass++ )  /* groups first */
    for ( n = 1 ; n < ef_entries ; n++ )
    { struct ef_entry *e = ef_table + n;
      if ( e->key == NULL || (e->nform > 1) != (pass == 0) ) continue;
      for ( i = 0 ; i < EF_ORDERS ; i++ )
        if ( e->misses[i] >= EF_WORTH && !e->refused[i] )
        { if ( ef_find(e,i,e->pcount[i]) ) e->misses[i] = 0;
          else ef_make(e,i);
          if ( e->nform > 1 && !e->refused[i] )  /* its trees need no tapes */
            for ( j = 0 ; j < e->nform ; j++ )
              ef_table[e->keys[j][1].op1.intval].misses[i] = 0;
        }
    }
} /* end ef_ready() */

/*****************************************************************
*
*  function: ef_expect()
*
*  purpose:  To be called between ef_ready() and a pass that evaluates n
*            formulas of the coordinates many times, with derivatives (order
*            1 or 2).  Makes their first tapes.  The number of evaluations
*            must not depend on the number of threads.
*/

void ef_expect(struct expnode **ex, int n, long evaluations, int order)
{ struct ef_entry *e;
  int i;

  if ( !canonical_order || (ef_mode != EF_FAST) || (evaluations < EF_WORTH) )
    return;
  if ( (n == 1) || ((e = ef_group_of(ex,n)) == NULL) )
  { if ( n > 1 )  /* no group, so one by one */
    { for ( i = 0 ; i < n ; i++ ) ef_expect(ex+i,1,evaluations,order);
      return;
    }
    e = ef_group_of(ex,1);
  }
  if ( (e == NULL) || e->refused[order] || e->slot[order][0].tape ) return;
  e->pcount[order] = SDIM;
  ef_make(e,order);
} /* end ef_expect() */

/*****************************************************************
*
*  function: ef_misses()
*
*  purpose:  A number that changes when a formula is evaluated without its
*            tape.  The old order of one thread does not need it.
*/

long ef_misses(void)
{ return canonical_order ? ef_missed : 0;
} /* end ef_misses() */

/*****************************************************************
*
*  function: ef_tape_for()
*
*  purpose:  The tape for one evaluation, or NULL if there is none.  This is
*            the only place where evaluations count as missed.
*/

static struct ef_tape *ef_tape_for(
  struct ef_entry *e,
  int pcount,
  int order,
  int count      /* of missed evaluations, if there is no tape */
)
{ struct ef_tape *tape;

  if ( e == NULL || e->refused[order] ) return NULL;
  tape = ef_find(e,order,pcount);
  if ( tape ) return tape;

  EF_SET(e->pcount[order],pcount);
#ifdef THREADS
  /* An edge between bands is calculated once for each, but counts once, so
     that tapes start in the same pass at every thread count. */
  if ( GET_THREAD_DATA->band_guest ) count = 0;
#endif
  if ( count ) EF_COUNT(ef_missed,count);
  if ( EF_COUNT(e->misses[order],count) < EF_WORTH && ef_mode != EF_CHECK ) return NULL;
  if ( (canonical_order && ef_mode != EF_CHECK) || threadflag ||
       GET_THREAD_DATA != &default_thread_data )
  { EF_SET(ef_wanted,1);
    return NULL;
  }
  if ( e->pass[order] == ef_pass && e->made[order] >= EF_KEPT ) return NULL;
  ef_make(e,order);
  return ef_find(e,order,pcount);
} /* end ef_tape_for() */

/*****************************************************************
*
*  function: ef_eval()
*
*  purpose:  Tries to answer eval(), eval_all() or eval_second(), for order
*            0, 1 or 2, with a tape.  Returns 0 if the tree has to be used:
*            also in check mode, for the debugger and to stop on an interrupt.
*/

int ef_eval(
  struct expnode *ex,
  REAL *x,
  int pcount,
  int order,
  REAL *f,
  REAL *df,
  REAL **d2f
)
{ struct ef_tape *tape;
  REAL flat[EF_MAXPARAMS*EF_MAXPARAMS];
  int i,j,good;

  if ( ef_mode != EF_FAST || breakflag || single_step_debugging ) return 0;
  tape = ef_tape_for(ef_group_of(&ex,1),pcount,order,1);
  if ( tape == NULL ) return 0;
  if ( perf_enabled ) perf_formula_begin(PERF_TAPE_RUNS);
  good = ef_run(tape,x,f,df,order > 1 ? flat : NULL);
  if ( perf_enabled ) perf_formula_end();
  if ( good && order > 1 )
    for ( i = 0 ; i < pcount ; i++ )
      for ( j = 0 ; j < pcount ; j++ ) d2f[i][j] = flat[i*pcount+j];
  return good;
} /* end ef_eval() */

/*****************************************************************
*
*  function: ef_eval_at()
*
*  purpose:  Tries to give the value and gradient of a constraint at a point
*            x where the vertex is or may be, from the last evaluation there or
*            with a tape.  Returns 0 if eval_all() has to be used, which then
*            counts the miss.  With "keep" it remembers the results.  Only
*            project_v_constr() may do that, as no two threads have the same
*            vertex there and the threads of other passes only read.
*/

int ef_eval_at(
  struct expnode *ex,
  REAL *x,
  vertex_id v_id,
  REAL *f,
  REAL *df,
  int keep
)
{ struct ef_tape *tape;
  struct ef_held *h = NULL;
  int i,k,n,good;

  if ( ef_mode != EF_FAST || breakflag || single_step_debugging ) return 0;
  tape = ef_tape_for(ef_group_of(&ex,1),SDIM,1,0);
  if ( tape == NULL ) return 0;

  n = valid_id(v_id) && id_type(v_id) == VERTEX ? loc_ordinal(v_id) : -1;
  if ( n >= 0 && n < ef_held_room )
  { h = ef_held + n;
    for ( i = 0 ; i < SDIM ; i++ )
      if ( h->x[i] != x[i] ) break;
    if ( i < SDIM )
    { if ( keep )
      { for ( i = 0 ; i < SDIM ; i++ ) h->x[i] = x[i];
        for ( k = 0 ; k < EF_HELD ; k++ ) h->serial[k] = 0;
        h->next = 0;
      }
    }
    else for ( k = 0 ; k < EF_HELD ; k++ )
      if ( h->serial[k] == tape->serial )
      { *f = h->f[k];
        for ( i = 0 ; i < SDIM ; i++ ) df[i] = h->df[k][i];
        return 1;
      }
  }
  else if ( keep && n >= 0 ) EF_SET(ef_held_wanted,1);

  if ( perf_enabled ) perf_formula_begin(PERF_TAPE_RUNS);
  good = ef_run(tape,x,f,df,NULL);
  if ( perf_enabled ) perf_formula_end();
  if ( good && keep && h )
  { k = h->next;
    h->next = (k+1) % EF_HELD;
    h->f[k] = *f;
    for ( i = 0 ; i < SDIM ; i++ ) h->df[k][i] = df[i];
    h->serial[k] = tape->serial;
  }
  return good;
} /* end ef_eval_at() */

/*****************************************************************
*
*  function: ef_eval_many()
*
*  purpose:  Tries to evaluate the formulas of an integrand at the n
*            points x, for point_formulas().  Returns 0 if they have to be
*            evaluated one by one.
*/

int ef_eval_many(
  struct expnode **ex,
  int nform,
  REAL **x,
  int n,
  int pcount,
  int order,
  struct gauss_block *g
)
{ struct ef_tape *tape;
  int good;

  if ( ef_mode != EF_FAST || breakflag || single_step_debugging ) return 0;
  /* The evaluations of a single formula will be counted one by one. */
  tape = ef_tape_for(ef_group_of(ex,nform),order > 0 ? pcount : 0,order,
                     nform > 1 ? n : 0);
  if ( tape == NULL ) return 0;
  if ( perf_enabled ) perf_formula_begin(PERF_TAPE_RUNS);
  good = ef_run_many(tape,x,n,g->f,order > 0 ? g->df : NULL,
                     order > 1 ? g->d2f : NULL);
  if ( perf_enabled ) perf_formula_end();
  g->nused = tape->nused;
  g->used = tape->used;
  return good;
} /* end ef_eval_many() */

/*****************************************************************
*
*  functions: ef_block_ready(), ef_eval_block()
*
*  purpose:  Whether there is a tape for formulas now, and running it at the
*            points q->pt of n elements, for the block functions of methods.
*            Results go to q->f and, for order 1, q->df, with the elements in
*            the last index and the bits of ef_run().  ef_eval_block()
*            returns 0 if there is no tape or one point fails.
*/

int ef_block_ready(
  struct expnode **ex,
  int nform,
  int pcount,
  int order
)
{ if ( ef_mode != EF_FAST || breakflag || single_step_debugging ) return 0;
  return ef_tape_for(ef_group_of(ex,nform),order > 0 ? pcount : 0,order,0) != NULL;
} /* end ef_block_ready() */

int ef_eval_block(
  struct expnode **ex,
  int nform,
  int n,
  int pcount,
  int order,
  struct quant_block *q,
  int *nused,        /* formulas that are not always zero, */
  const int **used   /* and which */
)
{ struct ef_tape *t;
  /* on a multiple of 16 bytes, for ef_pairs() */
  REAL *r = (REAL *)(((size_t)q->work + 15) & ~(size_t)15);
  REAL bad = 0.0;
  int i,m;

  if ( !ef_block_ready(ex,nform,pcount,order) ) return 0;
  t = ef_tape_for(ef_group_of(ex,nform),order > 0 ? pcount : 0,order,0);
  if ( t == NULL ) return 0;
  if ( perf_enabled ) perf_formula_begin(PERF_TAPE_RUNS);
  for ( i = 0 ; i < t->nconst ; i++ )
  { REAL *c = r + i*QBLOCK, value = t->consts[i];
    for ( m = 0 ; m < QBLOCK ; m++ ) c[m] = value;
  }
  for ( i = 0 ; i < t->ncoord ; i++ )
  { REAL *c = r + (t->nconst+i)*QBLOCK;
    memcpy(c,q->pt[t->coords[i]],n*sizeof(REAL));
    if ( n & 1 ) c[n] = c[n-1];
  }
  ef_steps(t,r,QBLOCK,n);
  for ( i = 0 ; i < t->nform ; i++ )
  { const REAL *v = r + t->out[i]*QBLOCK;
    for ( m = 0 ; m < n ; m++ ) bad += 0.0*v[m];
    memcpy(q->f[i],v,n*sizeof(REAL));
  }
  if ( order > 0 )
  { for ( i = 0 ; i < t->nform*pcount ; i++ ) memset(q->df[i],0,n*sizeof(REAL));
    for ( i = 0 ; i < t->nslope ; i++ )
    { const REAL *v = r + t->slope[2*i]*QBLOCK;
      for ( m = 0 ; m < n ; m++ ) bad += 0.0*v[m];
      memcpy(q->df[t->slope[2*i+1]],v,n*sizeof(REAL));
    }
  }
  if ( perf_enabled ) perf_formula_end();
  *nused = t->nused;
  *used = t->used;
  return bad == 0.0;
} /* end ef_eval_block() */

/*****************************************************************
*
*  functions: ef_check(), ef_check_many()
*
*  purpose:  In check mode, compare the tape with an answer of the tree.
*            Terms can cancel, as in a constraint at a point that is on it.
*            So the tape also runs with every operation changed by the
*            tolerance, and what that does to a result is allowed as well.
*            ef_check_many() does it for the formulas of a method instance
*            at one point, and ef_run_many() must have the bits of ef_run().
*/

#define EF_COPIES 3

static void ef_compare(
  struct ef_tape *tape,
  struct expnode **ex,
  int n,
  REAL *x,
  int pcount,
  int order,
  REAL *tree   /* values, first derivatives, second derivatives */
)
{ REAL out[4+1][EF_MAXOUT];
  int good[4+1];
  int slopes = order > 0 ? n*pcount : 0;
  int curves = order > 1 ? slopes*pcount : 0;
  int i,k;

  for ( k = 0 ; k <= 4 ; k++ )
  { REAL *row = out[k];
    good[k] = ef_run_any(k,tape,x,row,order > 0 ? row+n : NULL,
                         order > 1 ? row+n+slopes : NULL);
  }
  if ( n > 1 )
  { REAL f[EF_COPIES*MAXCOORD], df[EF_COPIES*MAXCOORD*2*MAXCOORD];
    REAL d2f[EF_COPIES*MAXCOORD*4*MAXCOORD*MAXCOORD];
    REAL *copies[EF_COPIES];
    int same;
    for ( k = 0 ; k < EF_COPIES ; k++ ) copies[k] = x;
    same = ef_run_many(tape,copies,EF_COPIES,f,order > 0 ? df : NULL,
                       order > 1 ? d2f : NULL) == good[0];
    if ( same && good[0] )
      for ( k = 0 ; k < EF_COPIES ; k++ )
      { for ( i = 0 ; i < n ; i++ )
          if ( f[k*n+i] != out[0][i] ) same = 0;
        for ( i = 0 ; i < slopes ; i++ )
          if ( df[k*slopes+i] != out[0][n+i] ) same = 0;
        for ( i = 0 ; i < curves ; i++ )
          if ( d2f[k*curves+i] != out[0][n+slopes+i] ) same = 0;
      }
    if ( !same )
    { sprintf(errmsg,"Compiled formulas of %.200s differ between one point and several.\n",
        ex[0]->name);
      kb_error(8776,errmsg,RECOVERABLE);
    }
  }
  if ( !good[0] ) return;  /* the tree would be used */
  for ( i = 0 ; i < n+slopes+curves ; i++ )
  { int j = i < n ? 0 : i < n+slopes ? i-n : i-n-slopes; /* which derivative */
    int form = i < n ? i : i < n+slopes ? j/pcount : j/(pcount*pcount);
    REAL allowed = EF_TOLERANCE*fabs(tree[i]) + 1e-300;
    REAL spread = 0.0;
    for ( k = 1 ; k <= 4 ; k++ )
      if ( good[k] && fabs(out[k][i]-out[0][i]) > spread )
        spread = fabs(out[k][i]-out[0][i]);
    if ( !(fabs(out[0][i]-tree[i]) <= allowed + spread) )
    { sprintf(errmsg,"Compiled formula of %.200s gives %.17g for %s %d, the tree %.17g.\n",
        ex[form]->name,(DOUBLE)out[0][i],i < n ? "value" : i < n+slopes ? "derivative" :
        "second derivative",i < n ? 0 : i < n+slopes ? j%pcount+1 : j%(pcount*pcount)+1,
        (DOUBLE)tree[i]);
      kb_error(8776,errmsg,RECOVERABLE);
    }
  }
} /* end ef_compare() */

void ef_check(
  struct expnode *ex,
  REAL *x,
  int pcount,
  int order,
  REAL *f,
  REAL *df,
  REAL **d2f
)
{ struct ef_tape *tape;
  REAL tree[EF_MAXOUT];
  int i,j;

  if ( ef_mode != EF_CHECK ) return;
  tape = ef_tape_for(ef_group_of(&ex,1),pcount,order,1);
  if ( tape == NULL ) return;
  tree[0] = *f;
  if ( order > 0 )
    for ( i = 0 ; i < pcount ; i++ ) tree[1+i] = df[i];
  if ( order > 1 )
    for ( i = 0 ; i < pcount ; i++ )
      for ( j = 0 ; j < pcount ; j++ ) tree[1+pcount+i*pcount+j] = d2f[i][j];
  ef_compare(tape,&ex,1,x,pcount,order,tree);
} /* end ef_check() */

void ef_check_many(
  struct expnode **ex,
  int nform,
  REAL *x,
  int pcount,
  int order,
  struct gauss_block *g    /* with the results of the trees */
)
{ struct ef_tape *tape;
  REAL tree[EF_MAXOUT];
  int slopes = nform*pcount, curves = slopes*pcount;
  int i;

  if ( ef_mode != EF_CHECK || nform < 2 ) return;
  tape = ef_tape_for(ef_group_of(ex,nform),order > 0 ? pcount : 0,order,1);
  if ( tape == NULL ) return;
  for ( i = 0 ; i < nform ; i++ ) tree[i] = g->f[i];
  if ( order > 0 )
    for ( i = 0 ; i < slopes ; i++ ) tree[nform+i] = g->df[i];
  if ( order > 1 )
    for ( i = 0 ; i < curves ; i++ ) tree[nform+slopes+i] = g->d2f[i];
  ef_compare(tape,ex,nform,x,pcount,order,tree);
} /* end ef_check_many() */
