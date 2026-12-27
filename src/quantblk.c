/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*************************************************************/

/*****************************************************************
*
*  File: quantblk.c
*
*  Purpose: Evaluates quantity methods on many elements at once, for the
*           loops calc_quants() and calc_quant_grads() of quantity.c.  Only
*           for methods with block functions in basic_gen_methods[].
*
*  Use:     The loops go over the elements as always, and ask
*           quant_block_take() for the result of a method on an element.
*           When there is none left, it gathers the coordinates of the next
*           QBLOCK elements that have such methods and lets each method
*           instance evaluate all of its elements.  So sums and forces are
*           added in the same order as without blocks, and every number has
*           the same bits.  Where a formula fails at a point, the results of
*           the instance are left out and the loop calls the usual function,
*           which raises the usual errors.
*
*           Blocks are for edges and facets of the linear model without
*           symmetry, when all formulas of the pass on that type of element
*           are compiled.  One that is not may assign a variable, which the
*           formulas on the next elements have to see.
*
*  Switch:  EVOLVER_BLOCKS=off    never use blocks
*           EVOLVER_BLOCKS=on     the default
*           EVOLVER_BLOCKS=check  use the usual functions, and raise error
*                    8777 where a block has other bits
*           EVOLVER_FORMULAS=tree or check also turns blocks off.
*/

#include "include.h"

#define QBLOCK_OFF   0
#define QBLOCK_ON    1
#define QBLOCK_CHECK 2
static int qblock_mode = QBLOCK_ON;

/*****************************************************************
*
*  function: quant_block_init()
*
*  purpose:  Reads EVOLVER_BLOCKS.  Called once at startup.
*/

void quant_block_init(void)
{ char *mode = getenv("EVOLVER_BLOCKS");

  qblock_mode = QBLOCK_ON;
#ifdef MPI_EVOLVER
  qblock_mode = QBLOCK_OFF;
#else
  if ( (mode == NULL) || (mode[0] == '\0') || (strcmp(mode,"on") == 0) ) return;
  if ( strcmp(mode,"off") == 0 ) qblock_mode = QBLOCK_OFF;
  else if ( strcmp(mode,"check") == 0 ) qblock_mode = QBLOCK_CHECK;
  else fprintf(stderr,"EVOLVER_BLOCKS must be off, on or check; using on.\n");
#endif
} /* end quant_block_init() */

/*****************************************************************
*
*  function: quant_block_start()
*
*  purpose:  Prepares a pass over one type of element, in the thread that
*            goes over it.  Returns NULL if the pass has no use for blocks.
*/

struct quant_block *quant_block_start(
  int type,
  int order   /* 0 for values, 1 for gradients */
)
{ struct quant_block *q = GET_THREAD_DATA->q_block;
  int k,j,any = 0;

  if ( qblock_mode == QBLOCK_OFF ) return NULL;
  if ( web.modeltype != LINEAR || web.symmetry_flag ) return NULL;
  if ( type == FACET )
  { if ( web.representation != SOAPFILM || SDIM != 3 ) return NULL;
    if ( !mesh_cache_current() ) return NULL;
  }
  else if ( type != EDGE || web.representation == SIMPLEX ) return NULL;
  /* These also read the vertices of the element after its methods. */
  if ( order > 0 && compound_quant_list_head >= 0 ) return NULL;

  for ( k = LOW_INST ; k < meth_inst_count ; k++ )
  { struct method_instance *mi = METH_INSTANCE(k);
    struct gen_quant_method *gm = basic_gen_methods + mi->gen_method;
    if ( (mi->flags & Q_DELETED) || !(mi->flags & Q_DOTHIS) || mi->type != type )
      continue;
    if ( gm->block_value )
    { if ( !ef_block_ready(mi->expr,SDIM,SDIM,order) ) return NULL;
      any = 1;
    }
    else for ( j = 0 ; j < MAXMEXPR ; j++ )
      if ( mi->expr[j] && !ef_block_ready(mi->expr+j,1,SDIM,order) ) return NULL;
  }
  if ( !any ) return NULL;

  if ( q == NULL )
  { q = (struct quant_block *)my_list_calloc(1,sizeof(struct quant_block),
                                             ETERNAL_BLOCK);
    GET_THREAD_DATA->q_block = q;
  }
  q->type = type;
  q->order = order;
  q->checking = (qblock_mode == QBLOCK_CHECK);
  q->count = 0;
  q->row = q->taken = -1;
  return q;
} /* end quant_block_start() */

/*****************************************************************
*
*  function: block_add()
*
*  purpose:  Puts an element in the block if it has methods with block
*            functions.  Returns 0 if there is no room for it.
*/

static int block_add(
  struct quant_block *q,
  element_id id
)
{ struct element *e_ptr = elptr(id);
  int meth_offset = get_meth_offset(q->type);
  int global = global_meth_inst_count[q->type];
  int total = global + e_ptr->method_count;
  int row = q->count, slots = q->slots;
  int i,j,k;

  if ( total == 0 ) return 1;
  for ( k = 0 ; k < total ; k++ )
  { int m = k < global ? global_meth_inst[q->type][k] :
                abs(((int*)((char*)e_ptr+meth_offset))[k-global]);
    struct method_instance *mi = METH_INSTANCE(m);
    struct quant_batch *b;
    if ( !(mi->flags & Q_DOTHIS) || mi->type != q->type ||
         !basic_gen_methods[mi->gen_method].block_value ) continue;
    if ( slots == QSLOTS ) break;
    for ( i = 0 ; i < q->nbatch && q->batch[i].method != m ; i++ ) ;
    b = q->batch + i;
    if ( i == q->nbatch )
    { if ( i == QBATCHES ) break;
      b->method = m;
      b->count = 0;
      q->nbatch++;
    }
    if ( b->count == QBLOCK ) break;
    b->row[b->count] = row;
    q->slot_batch[slots] = i;
    q->slot_place[slots++] = b->count++;
  }
  if ( k < total )  /* take it out again */
  { while ( slots > q->slots )
    { struct quant_batch *b = q->batch + q->slot_batch[--slots];
      if ( --b->count == 0 ) q->nbatch--;
    }
    return 0;
  }
  if ( slots == q->slots ) return 1;

  if ( q->type == FACET ) mesh_get_facet_verts(id,q->v[row]);
  else
  { q->v[row][0] = get_edge_tailv(id);
    q->v[row][1] = get_edge_headv(id);
  }
  for ( i = 0 ; i < (q->type == FACET ? FACET_VERTS : 2) ; i++ )
  { REAL *x = get_coord(q->v[row][i]);
    for ( j = 0 ; j < SDIM ; j++ ) q->all.x[i][j][row] = x[j];
  }
  q->all.sign[row] = (q->type == FACET ?
      (get_fattr(id) & NEGBOUNDARY) : (get_eattr(id) & NEGBOUNDARY)) ? -1.0 : 1.0;
  q->id[row] = id;
  q->first[row] = q->slots;
  q->slots = slots;
  q->count++;
  return 1;
} /* end block_add() */

/*****************************************************************
*
*  function: block_fill()
*
*  purpose:  Gathers elements from id on and evaluates their methods.  The
*            elements are those of the thread's list, or of the whole model
*            if it is NULL.
*/

static void block_fill(
  struct quant_block *q,
  element_id id,
  element_id *list,
  int left           /* elements in the list */
)
{ int verts = (q->type == FACET) ? FACET_VERTS : 2;
  struct block_geom *all = &q->all;
  int i,j,k,n;

  q->count = q->slots = q->nbatch = 0;
  if ( list )
    for ( i = 0 ; i < left && q->count < QBLOCK ; i++ )
    { if ( !block_add(q,list[i]) ) break; }
  else
    for ( ; valid_id(id) && q->count < QBLOCK ; id = elptr(id)->forechain )
    { if ( !(elptr(id)->attr & ALLOCATED) ) continue;
      if ( !block_add(q,id) ) break;
    }
  n = q->count;

  for ( i = 1 ; i < verts ; i++ )
    for ( j = 0 ; j < SDIM ; j++ )
      for ( k = 0 ; k < n ; k++ )
        all->side[i-1][j][k] = all->x[i][j][k] - all->x[0][j][k];
  if ( q->type == FACET )
    for ( j = 0 ; j < 3 ; j++ )
    { int jj = (j+1)%3, jjj = (j+2)%3;
      for ( k = 0 ; k < n ; k++ )
        all->normal[j][k] = all->side[0][jj][k]*all->side[1][jjj][k]
                          - all->side[0][jjj][k]*all->side[1][jj][k];
    }

  for ( i = 0 ; i < q->nbatch ; i++ )
  { struct quant_batch *b = q->batch + i;
    struct method_instance *mi = METH_INSTANCE(b->method);
    struct gen_quant_method *gm = basic_gen_methods + mi->gen_method;
    if ( b->count == n ) q->geom = all;
    else
    { struct block_geom *some = q->geom = &q->some;
#define PICK(field) \
      for ( k = 0 ; k < b->count ; k++ ) some->field[k] = all->field[b->row[k]];
      PICK(sign)
      for ( j = 0 ; j < SDIM ; j++ )
      { int m;
        for ( m = 0 ; m < verts ; m++ ) PICK(x[m][j])
        for ( m = 0 ; m < verts-1 ; m++ ) PICK(side[m][j])
        if ( q->type == FACET ) PICK(normal[j])
      }
#undef PICK
    }
    b->good = (*(q->order ? gm->block_grad : gm->block_value))(q,b);
  }
} /* end block_fill() */

/*****************************************************************
*
*  function: quant_block_take()
*
*  purpose:  The result of method q_info->method on element q_info->id, to be
*            asked for in the order of the methods of the element.  A
*            gradient is put in q_info, with the vertices.  Returns 0 if the
*            method has to be called, as always in check mode.
*/

int quant_block_take(
  struct quant_block *q,
  struct qinfo *q_info,
  element_id *list,  /* as for block_fill() */
  int left,
  REAL *value
)
{ struct quant_batch *b;
  int i,j,s,place;

  if ( !basic_gen_methods[METH_INSTANCE(q_info->method)->gen_method].block_value )
    return 0;
  if ( q->row < 0 || q->row >= q->count || !equal_id(q->id[q->row],q_info->id) )
  { if ( ++q->row >= q->count )
    { q->row = 0;
      block_fill(q,q_info->id,list,left);
      if ( q->count == 0 ) q->row = -1;
    }
    if ( q->row < 0 || !equal_id(q->id[q->row],q_info->id) )
    { q->count = 0;  /* one with too many methods; start again after it */
      q->taken = -1;
      return 0;
    }
    q->next = q->first[q->row];
  }
  s = q->next++;
  if ( s >= (q->row+1 < q->count ? q->first[q->row+1] : q->slots) )
  { q->taken = -1; return 0; }
  b = q->batch + q->slot_batch[s];
  place = q->slot_place[s];
  q->taken = (b->method == q_info->method && b->good) ? s : -1;
  if ( q->taken < 0 || q->checking ) return 0;

  *value = b->value[place];
  if ( q->order > 0 )
  { q_info->vcount = (q->type == FACET) ? FACET_VERTS : 2;
    for ( i = 0 ; i < q_info->vcount ; i++ )
    { q_info->v[i] = q->v[q->row][i];
      q_info->wraps[i] = 0;
      for ( j = 0 ; j < SDIM ; j++ )
        q_info->grad[i][j] = b->grad[i][j][place];
    }
  }
  return 1;
} /* end quant_block_take() */

/*****************************************************************
*
*  function: quant_block_check()
*
*  purpose:  In check mode, compares the result that quant_block_take()
*            held back with that of the usual function.
*/

void quant_block_check(
  struct quant_block *q,
  struct qinfo *q_info,
  REAL value
)
{ struct quant_batch *b;
  int i,j,place,same;

  if ( !q->checking || q->taken < 0 ) return;
  b = q->batch + q->slot_batch[q->taken];
  place = q->slot_place[q->taken];
  same = (b->value[place] == value);
  if ( q->order > 0 )
    for ( i = 0 ; i < ((q->type == FACET) ? FACET_VERTS : 2) ; i++ )
    { if ( !equal_id(q->v[q->row][i],q_info->v[i]) ) same = 0;
      for ( j = 0 ; j < SDIM ; j++ )
        if ( b->grad[i][j][place] != q_info->grad[i][j] ) same = 0;
    }
  q->taken = -1;
  if ( same ) return;
  sprintf(errmsg,"Method instance %.100s on element %s: %.17g in a block, but %.17g, or the gradients differ.\n",
    METH_INSTANCE(q_info->method)->name,ELNAME(q_info->id),
    (DOUBLE)b->value[place],(DOUBLE)value);
  kb_error(8777,errmsg,RECOVERABLE);
} /* end quant_block_check() */
