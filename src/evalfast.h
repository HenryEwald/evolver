/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/* evalfast.h: compiled formulas.  See evalfast.c for the rules.
   Include it after include.h. */

struct ef_tape;

/* Most registers a tape may use, as they are on the stack of ef_run(). */
#define EF_MAXREGS 512

/* Largest derivative order that ef_compile() accepts. */
#define EF_MAXORDER 2

/* Returns 1 and the tape, or 0 if the formulas cannot be compiled. */
int  ef_compile (struct expnode **,int,int,int,struct ef_tape **);

/* Returns 1 with the values and, in the arrays that are not NULL, the first
   and the second derivatives, or 0 if the tree has to be evaluated. */
int  ef_run (const struct ef_tape *,const REAL *,REAL *,REAL *,REAL *);

/* ef_run() at up to EF_POINTS points; the results of a point follow those of
   the point before it.  Returns 0, with the results undefined, if one fails. */
#define EF_POINTS GAUSS_BLOCK
int  ef_run_many (const struct ef_tape *,REAL **,int,REAL *,REAL *,REAL *);

void ef_free (struct ef_tape *);
int  ef_length (const struct ef_tape *);

/* Why the last ef_compile() returned 0: the type of the tree node that is
   not supported, or 0 for a size or order above the limits. */
extern int ef_refused_node;
