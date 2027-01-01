/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/


/*************************************************************
*
*     file:        dump.c
*
*     Contents:  Functions for making ASCII dump file of surface.
*/

char *color_names[] = {
     "clear",  
     "black",
     "blue",
     "green",
     "cyan",
     "red",
     "magenta",
     "brown",
     "lightgray",
     "darkgray",
     "lightblue",
     "lightgreen",
     "lightcyan",
     "lightred",
     "lightmagenta",
     "yellow",
     "white",
     };
#define COLORNAME(n) (((n)<-1)||((n)>WHITE)?"black":color_names[(n)+1])

#if defined(_WIN32) && !defined(_WIN32_WINNT)
#define _WIN32_WINNT 0x0600  /* GetFinalPathNameByHandle */
#endif
#include "include.h"
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifdef _WIN32
#include <io.h>
#endif
#include <errno.h>
#ifndef _WIN32
#include <unistd.h>
#endif
#include "lex.h"
#include "ytab.h"

void list_forwards (void);

/* Room for any datafile name, an MPI task suffix and ".dmp". */
#define DUMPNAMESIZE (PATHSIZE+40)

/**************************************************************************
*
* function: exact_real()
*
* purpose: Shortest decimal text that reads back as the same REAL, using the
*          same atof() as the datafile scanner.
* return:  Pointer to one of a few rotating static buffers, so several
*          results can be used in one sprintf.
*/

char *exact_real(REAL value)
{ static char bufs[8][64];
  static int next;
  char *buf = bufs[next];

  next = (next+1) % 8;
  real_text(buf,value);
  return buf;
} // end exact_real()

/**************************************************************************
*
* function: save_pscale()
*
* purpose: whether a dump needs the optimization scale of a parameter.
*          Variables the program made itself were never given a scale and
*          have pscale and pdelta zero; only for them is zero left out.
*/

static int save_pscale(struct global *g)
{ if ( g->attr.varstuff.pscale == 1.0 ) return 0;
  return (g->attr.varstuff.pscale != 0.0) || (g->attr.varstuff.delta != 0.0)
      || (g->flags & OPTIMIZING_PARAMETER);
} // end save_pscale()

/**************************************************************************
*
* function: default_dump_name()
*
* purpose: Datafile name plus ".dmp", in a buffer of DUMPNAMESIZE.
*/

static void default_dump_name(char *dest)
{
  strncpy(dest,datafilename,PATHSIZE-1);
  dest[PATHSIZE-1] = 0;
#ifdef MPI_EVOLVER
  sprintf(dest+strlen(dest),".task%d",this_task);
#endif
  strcat(dest,".dmp");
} // end default_dump_name()

/********************************************************
*
*  Function: dump()
*
*  Purpose: Dumps configuration to ASCII file in format
*           suitable for read-in.  This is just the 
*           interactive part, which calls do_dump().
*
*/

void dump()
{
  char name[DUMPNAMESIZE];
  char defaultname[DUMPNAMESIZE];

  default_dump_name(defaultname);
  sprintf(msg,"Enter name of dump file (%s): ",defaultname);
  prompt(msg,name,sizeof(name));
  if ( name[0] == 0 ) do_dump(defaultname);
  else do_dump(name);

} // end dump()

/****************************************************************************
*
* function: element_text()
*
* purpose: name of an element with its type.  Worker threads use it, so it does
*          without the shared buffers of ELNAME().
*/

static void element_text(char *dest, char *type, element_id id)
{ if ( !valid_id(id) ) { strcpy(dest,"none"); return; }
#ifdef MPI_EVOLVER
  sprintf(dest,"%s[%d@%d]",type,(int)(id&OFFSETMASK)+1,id_task(id));
#else
  sprintf(dest,"%s[%d]",type,(int)(id&OFFSETMASK)+1);
#endif
} // end element_text()

/****************************************************************************
*
* function: print_data_value()
*
* purpose: print string representation of datatype value.
*/

void print_data_value(
  char *dest,
  int type,
  void *src,
  int maxspace, // in dest
  int mode
)
{   if ( type == ELEMENTID_TYPE )
      type = id_type(*(element_id*)src) + VERTEX_TYPE;

    switch ( type )
    { case REAL_TYPE:
          if ( mode == PRINT_DUMP || mode == PRINT_ATTR )
          { real_text(dest,*(REAL *)src); break; }
          sprintf(dest,
#ifdef FLOAT128
              "%2.*Qg",DPREC,*(REAL *)src);
#elif defined(LONGDOUBLE)
              "%2.*Lg",DPREC,*(REAL *)src);
#else
              "%2.15g",*(REAL *)src);
#endif
          break; 
       case INTEGER_TYPE:
            sprintf(dest,"%d",*(int*)src);
            break;
       case UINT_TYPE:
            sprintf(dest,"%u",*(unsigned int*)src);
            break;
       case CHAR_TYPE:
            sprintf(dest,"%d",*(char*)src);
            break;
       case UCHAR_TYPE:
            sprintf(dest,"%u",*(unsigned char*)src);
            break;
       case SHORT_TYPE:
            sprintf(dest,"%d",*(short int*)src);
            break;
       case USHORT_TYPE:
            sprintf(dest,"%u",*(unsigned short int*)src);
            break;
       case LONG_TYPE:
            sprintf(dest,"%ld",*(long int*)src);
            break;
       case ULONG_TYPE:
            sprintf(dest,"%lu",*(unsigned long int*)src);
            break;
       case STRING_TYPE: 
            if ( *(char**)src == NULL )
              strcpy(dest,"\"\"");
            else if ( mode == PRINT_DUMP )
              convert_string(*(char**)src,dest,maxspace);
            else
            { if ( strlen(*(char**)src) > maxspace-5 )
                kb_error(6222,"String length exceeds maximum length.\n",RECOVERABLE);
              sprintf(dest,"\"%s\"",*(char**)src);
            }
            break;
       case PTR_TYPE:
            sprintf(dest,"%p",*(char**)src);
            break;
       case VERTEX_TYPE:
            element_text(dest,"vertex",*(element_id*)src);
            break;
       case EDGE_TYPE:
            element_text(dest,"edge",*(element_id*)src);
            break;
       case FACET_TYPE:
            element_text(dest,"facet",*(element_id*)src);
            break;
       case BODY_TYPE:
            element_text(dest,"body",*(element_id*)src);
            break;
       case FACETEDGE_TYPE:
            element_text(dest,"facetedge",*(element_id*)src);
            break;
       case BOUNDARY_TYPE:
            sprintf(dest,"%s",web.boundaries[*(int*)src].name);
            break;
       case CONSTRAINT_TYPE:
            sprintf(dest,"%s",get_constraint(*(int*)src)->name);
            break;
       case QUANTITY_TYPE:
            sprintf(dest,"%s",GEN_QUANT(*(int*)src)->name);
            break;
       case INSTANCE_TYPE:
            sprintf(dest,"%s",METH_INSTANCE(*(int*)src)->name);
            break;
       case PROCEDURE_TYPE:
            sprintf(dest,"%s",globals(*(int*)src)->name);
            break;
       default: 
            if ( type >= 0 && type < NUMDATATYPES )
             sprintf(errmsg,"Printing of type \"%s\" not implemented.\n",
              datatype_name[type]);
            else sprintf(errmsg,"Illegal datatype %d\n",type);
            kb_error(3667,errmsg,RECOVERABLE);
     }
} // print_data_value()

/***********************************************************************
*
* function: print_array()
*
* purpose: Print array elements in bracket-delimited form.  Used in
*          top_dump and print array.
*/
void print_array(
  struct array *a,
  void *datastart, /* if not in struct array */
  int mode /* PRINT_PLAIN or PRINT_DUMP (for strings in dump files) */
)
{ int k;
  int spots[100];
  int depth;
  char * spot;

  spot = datastart ? datastart : ((char*)a + a->datastart);

  if ( a->dim == 0 ) 
  {
    print_data_value(msg+strlen(msg),a->datatype,spot,msgmax-100,mode);
    strcat(msg,"\n");
    outstring(msg);
    return;
  }

  outstring("{");
  depth = 1;
  spots[depth] = 0;
  for (;;)
  { msg[0] = 0;
    if ( spots[depth] < a->sizes[depth-1] && depth < a->dim )
    { outstring("{"); depth++; spots[depth] = 0; continue; }
    if ( depth == a->dim )
    { for ( k = 0 ; k < a->sizes[depth-1] ; k++ )
      { 
        print_data_value(msg+strlen(msg),a->datatype,spot,msgmax-100,mode);
        spot += a->itemsize;
        if ( k < a->sizes[depth-1] - 1 ) strcat(msg,",");
        if ( (strlen(msg) > 60) && (k < a->sizes[depth-1] - 1) ) 
        { outstring(msg); 
          strcpy(msg,"\n ");
        }
      }
      outstring(msg);
    }
    outstring("}");
    depth--;
    if ( depth > 0 && (spots[depth]++ < a->sizes[depth-1]-1) )
    { int i;
      outstring(",\n");
      for ( i = 0 ; i < depth ; i++ ) outstring(" ");
    }
    if ( depth == 0 ) break;

    if ( breakflag ) break;  /* in case of runaway print, user interrupt */
  }
  outstring("\n");
} /* end print_array */


/***********************************************************************
*
* functions: put_data_value(), put_attribute()
*
* purpose: Add an attribute value or the values of an array attribute, in
*          bracket-delimited form, to the text of an element.
*/

static void put_data_value(
  struct dumptext *t,
  int type,
  void *src,
  int maxspace
)
{ dumptext_room(t,msgmax);
  print_data_value(t->s+t->length,type,src,maxspace,PRINT_ATTR);
  t->length += strlen(t->s+t->length);
} // end put_data_value()

static void put_attribute(
  struct dumptext *t,
  struct extra *ex,
  void *datastart
)
{ int k;
  int spots[100];
  int depth;
  char * spot = datastart;
  size_t linestart;  /* in the text, not counting the brackets */

  if ( ex->array_spec.dim == 0 ) /* scalar */
  { put_data_value(t,ex->type,spot,msgmax-5);
    return;
  }

  put_text(t,"{");
  depth = 1;
  spots[depth] = 0;
  linestart = t->length;
  for (;;)
  { if ( (spots[depth] < ex->array_spec.sizes[depth-1]) && (depth < ex->array_spec.dim) )
    { put_text(t,"{"); linestart++; depth++; spots[depth] = 0; continue; }
    if ( depth == ex->array_spec.dim )
    { for ( k = 0 ; k < ex->array_spec.sizes[depth-1] ; k++ )
      { put_data_value(t,ex->type,spot,msgmax-100);
        spot += ex->array_spec.itemsize;
        if ( k < ex->array_spec.sizes[depth-1] - 1 )
        { put_text(t,",");
          if ( t->length - linestart > 70 )
          { put_text(t,"\n   ");
            linestart = t->length;
          }
        }
      }
    }

    put_text(t,"}"); linestart++;
    depth--;
    if ( depth > 0 && (spots[depth]++ < ex->array_spec.sizes[depth-1]-1) )
    { put_text(t,","); linestart++;
      if ( t->length - linestart > 70 )
      { put_text(t,"\n   ");
        linestart = t->length;
      }
    }
    if ( depth == 0 ) break;
  }
  put_text(t," ");
} /* end put_attribute() */

/***********************************************************************
*
* function: print_array_attribute()
*
* purpose: Print attribute array elements in bracket-delimited form.
*/
void print_array_attribute(
  struct extra *ex,
  void *datastart
)
{ static struct dumptext text;

  text.length = 0;
  put_attribute(&text,ex,datastart);
  outstring(text.s);
} /* end print_array_attribute() */

/************************************************************************
*
* function: top_dump()
*
* purpose: Write out top part of datafile.
*/

void top_dump(FILE *fd  /* destination file */)
{
  int i,j,k;
  struct gen_quant *q;
  struct method_instance *mi;
  FILE *old_fd = outfd;
  int e_type;
  int did_section_title = 0;

  outfd = fd;

  sprintf(msg,"// datafilename: %s\n",datafilename);
  outstring(msg);
  if ( needed_version[0] )
  { sprintf(msg,"\nEvolver_version \"%s\"  // minimal version needed\n\n",
        needed_version);
    outstring(msg);
  }

  if ( warnings_suppressed_count ) 
    outstring("\n");for ( i = 0 ; i < warnings_suppressed_count ; i++ )
  { sprintf(msg,"suppress_warning %d\n",warnings_suppressed[i]);
    outstring(msg);
  }
  if ( i ) 
    outstring("\n");

  if ( keep_macros_flag )
  { outstring("keep_macros\n");
    dump_macros();
  }

  if ( match_id_flag )
    outstring("keep_originals\n");

  if ( mpi_local_bodies_flag )
    outstring("mpi_local_bodies\n");

  if ( match_id_flag ) // keep_originals
  { sprintf(msg,"vertices_predicted    %6d\n",web.skel[VERTEX].max_ord+1);
    outstring(msg);
    sprintf(msg,"edges_predicted       %6d\n",web.skel[EDGE].max_ord+1);
    outstring(msg);
    sprintf(msg,"facets_predicted      %6d\n",web.skel[FACET].max_ord+1);
    outstring(msg);
    sprintf(msg,"facetedges_predicted  %6d\n",web.skel[FACETEDGE].max_ord+1);
    outstring(msg);
    sprintf(msg,"bodies_predicted      %6d\n",web.skel[BODY].max_ord+1);
    outstring(msg);
  }
  else
  { sprintf(msg,"vertices_predicted    %6ld\n",web.skel[VERTEX].count+1);
    outstring(msg);
    sprintf(msg,"edges_predicted       %6ld\n",web.skel[EDGE].count+1);
    outstring(msg);
    sprintf(msg,"facets_predicted      %6ld\n",web.skel[FACET].count+1);
    outstring(msg);
    sprintf(msg,"facetedges_predicted  %6ld\n",web.skel[FACETEDGE].count+1);
    outstring(msg);
    sprintf(msg,"bodies_predicted      %6ld\n",web.skel[BODY].count+1);
    outstring(msg);
  }
  sprintf(msg,"quantities_predicted       %6d\n",gen_quant_count);
  outstring(msg);
  sprintf(msg,"method_instances_predicted %6d\n",meth_inst_count);
  outstring(msg);

  if ( volume_method_name[0] )
  { sprintf(msg,"volume_method_name \"%s\"\n",volume_method_name); 
    outstring(msg);
  }
  if ( length_method_name[0] )
  { sprintf(msg,"length_method_name \"%s\"\n",length_method_name); 
    outstring(msg);
  }
  if ( area_method_name[0] )
  { sprintf(msg,"area_method_name \"%s\"\n",area_method_name); 
    outstring(msg);
  }

#ifdef FLOAT128
  sprintf(msg,"// Total energy: %2.*Qg\n",DPREC,web.total_energy);
#elif defined(LONGDOUBLE)
  sprintf(msg,"// Total energy: %2.*Lg\n",DPREC,web.total_energy);
#else
  sprintf(msg,"// Total energy: %2.15g\n",web.total_energy);
#endif 
  outstring(msg);
  /* dynamic libraries */
  for ( i = 0 ; i < MAX_DLL ; i++ )
     if ( dll_list[i].name )
     { sprintf(msg,"LOAD_LIBRARY \"%s\"\n",dll_list[i].name);
       outstring(msg);
     }
  /* model info dump */
  if ( web.representation == SIMPLEX ) outstring("SIMPLEX_REPRESENTATION\n"); 
  if ( SDIM != 3 ) 
      { sprintf(msg,"SPACE_DIMENSION %d\n",SDIM); outstring(msg); }
  if ( web.representation == STRING ) outstring("STRING\n\n");
  else if ( web.representation == SOAPFILM ) outstring("SOAPFILM\n\n");
  else { sprintf(msg,"SURFACE_DIMENSION %d\n\n",web.dimension); outstring(msg); }
  if ( web.modeltype == LINEAR ) outstring("LINEAR\n\n");
  else if ( web.modeltype == LAGRANGE ) 
  { sprintf(msg, "LAGRANGE\nlagrange_order %d\n\n",web.lagrange_order);
    outstring(msg);
  }
  else outstring("QUADRATIC\n\n");
  if ( web.symmetry_flag && !web.torus_flag )
     { sprintf(msg,"SYMMETRY_GROUP \"%s\"\n\n",symmetry_name); outstring(msg); }


  if ( web.motion_flag )  /* do scale before parameters, since scale is
                             parameter attribute */
     { sprintf(msg,"SCALE: %s     FIXED\n\n",exact_real(web.scale)); outstring(msg); }
  else if ( web.scale != 0.1 )
     { sprintf(msg,"SCALE: %s\n\n",exact_real(web.scale)); outstring(msg); }

  list_top_procedures(LIST_PROTO); /* protos here, in case of on_assign_call */

  /* global variables */
  for ( i = 0 ; i < web.global_count ; i++ )
  { struct global *g = globals(i);
    if ( square_curvature_flag && (i == (square_curvature_param&GLOBMASK)) )
      continue;
    if ( mean_curv_int_flag && (i == (mean_curvature_param&GLOBMASK)) )
      continue;
    if ( sqgauss_flag && (i == (sqgauss_param|GLOBMASK)) ) continue;
    if ( g->flags & GLOB_LOCALVAR ) continue;
    if ( g->flags2 & NO_DUMP_BIT ) continue;
    if ( g->flags & FILE_VALUES )
    {
      sprintf(msg,"PARAMETER %s ",g->name);
      outstring(msg); 
      if ( reflevel == 0 )
         sprintf(msg,"PARAMETER_FILE \"%s\" \n",
              g->value.file.value_file); 
      else    sprintf(msg,"PARAMETER_FILE \"%s\" \n","not dumped");
      outstring(msg); 
    }
    else if ( (g->flags & ORDINARY_PARAM) &&
          !(g->flags & (INTERNAL_NAME|QUANTITY_TYPES)) )
      { if ( g->flags & OPTIMIZING_PARAMETER )
            sprintf(msg,"OPTIMIZING_PARAMETER %s ",g->name);
        else 
            sprintf(msg,"PARAMETER %s ",g->name); 
    outstring(msg); 
         sprintf(msg,"= %s ",exact_real(g->value.real)); outstring(msg);
         if ( g->attr.varstuff.delta != OPTPARAM_DELTA 
           && g->attr.varstuff.delta != 0.0 )
         {
            sprintf(msg,"pdelta = %s ",exact_real(g->attr.varstuff.delta));
            outstring(msg); 
         }
         if ( save_pscale(g) )
         {
            sprintf(msg,"pscale = %s ",exact_real(g->attr.varstuff.pscale));
            outstring(msg); 
         }
         if ( g->attr.varstuff.on_assign_call )
         { sprintf(msg,"on_assign_call %s ",globals(g->attr.varstuff.on_assign_call)->name);
           outstring(msg);
         }
         outstring("\n"); 
      }
      else if ( g->flags & ARRAY_PARAM )        
      { struct array *a = g->attr.arrayptr;
        if ( !(g->flags & INTERNAL_NAME) )
          if ( a )  /* declaration might not have been executed */
          {
            sprintf(msg,"define %s",g->name);
            strcat(msg," ");
            strcat(msg,datatype_name[g->type]);
            for ( j = 0 ; j < a->dim ; j++ )
              sprintf(msg+strlen(msg),"[%d]",a->sizes[j]);
            outstring(msg);
            outstring(" =\n");
            print_array(a,NULL,PRINT_DUMP);
            outstring("\n");
          }
      }
   }

  list_forwards(); /* constraint names, etc. */
  list_top_procedures(LIST_FULL); /* protos, then full */
  
  if ( web.full_flag ) outstring("TORUS_FILLED\n");  
  else if ( web.torus_flag ) outstring("TORUS\n");
  if ( web.torus_flag || torus_period_expr[0][0].root )
     { outstring("PERIODS\n");
       for ( i = 0 ; i < SDIM ; i++ )
       { for ( j = 0 ; j < SDIM ; j++ )
         { outstring(" "); 
           outstring(print_express(&torus_period_expr[i][j],' '));
         }
         outstring("\n"); 
       }
       outstring("//Numerical values of periods:\n");
       for ( i = 0 ; i < SDIM ; i++ )
       { outstring("// ");
         for ( j = 0 ; j < SDIM ; j++ )
         { 
#ifdef FLOAT128
           sprintf(msg," %*.*Qf ",DWIDTH,DPREC,web.torus_period[i][j]);
#elif defined(LONGDOUBLE)
           sprintf(msg," %*.*Lf ",DWIDTH,DPREC,web.torus_period[i][j]);
#else
           sprintf(msg," %18.15f ",web.torus_period[i][j]);
#endif 
           outstring(msg);
         }
         outstring("\n"); 
       }
       outstring("\n"); 
     }

  if ( torus_display_period_expr[0][0].root )
     { outstring("DISPLAY_PERIODS\n");
       for ( i = 0 ; i < SDIM ; i++ )
       { for ( j = 0 ; j < SDIM ; j++ )
         { outstring(" "); 
           outstring(print_express(&torus_display_period_expr[i][j],' '));
         }
         outstring("\n"); 
       }
       outstring("//Numerical values of periods:\n");
       for ( i = 0 ; i < SDIM ; i++ )
       { outstring("// ");
         for ( j = 0 ; j < SDIM ; j++ )
         { 
#ifdef FLOAT128
           sprintf(msg," %*.*Qf ",DWIDTH,DPREC,web.torus_display_period[i][j]);
#elif defined(LONGDOUBLE)
           sprintf(msg," %*.*Lf ",DWIDTH,DPREC,web.torus_display_period[i][j]);
#else
           sprintf(msg," %18.15f ",web.torus_display_period[i][j]);
#endif 
           outstring(msg);
         }
         outstring("\n"); 
       }
       outstring("\n"); 

       outstring("DISPLAY_ORIGIN\n");
       for ( i = 0 ; i < SDIM  ; i++ )
       {
           sprintf(msg," %18s ",exact_real(web.display_origin[i]));
           outstring(msg);
           outstring("\n");
       }
     }

  outstring("\n"); 
  if ( transform_gen_count > 0 )
  { int n = web.torus_flag?transform_gen_count-SDIM:transform_gen_count;
    if ( n > 0 )
    { sprintf(msg,"VIEW_TRANSFORM_GENERATORS %d \n",n); 
      outstring(msg); 
      for ( k = 0 ; k < n ; k++ )
      { if ( transform_gen_swap[k] ) 
          outstring("swap_colors\n");
        for ( i = 0 ; i <= SDIM ;i++ )
        { for ( j = 0 ; j <= SDIM ; j++ )
          { outstring(print_express(&view_transform_gens_expr[k][i][j],' ')); 
            outstring("  ");
          }
          outstring("\n"); 
        }
        outstring("\n"); 
      }
    }
  }
  else if ( transform_count > 1 )
  { sprintf(msg,"VIEW_TRANSFORMS %d \n",transform_count-1); 
    outstring(msg); 
    for ( k = 1 ; k < transform_count ; k++ )
    { if ( transform_colors[k] == SWAP_COLORS )
         outstring("swap_colors\n");
      else if ( transform_colors[k] != SAME_COLOR )
      { sprintf(msg,"color %s\n",COLORNAME(transform_colors[k]));
        outstring(msg);
      }
      for ( i = 0 ; i <= SDIM ;i++ )
      { for ( j = 0 ; j <= SDIM ; j++ )
        { sprintf(msg,"%18s  ",exact_real(view_transforms[k][i][j]));
          outstring(msg); 
        }
        outstring("\n"); 
      }
      outstring("\n"); 
    }
  }
  if ( web.meritfactor != 0.0 )
  { sprintf(msg,"MERIT_FACTOR: %s\n\n",exact_real(web.meritfactor)); outstring(msg); }
  if ( web.gravflag )
  { sprintf(msg,"GRAVITY_CONSTANT: %s\n\n",exact_real(web.grav_const)); outstring(msg); }
  if ( web.diffusion_flag || (web.diffusion_const != 0.0) )
  { sprintf(msg,"DIFFUSION: %s\n\n",exact_real(web.diffusion_const)); outstring(msg); }
  if ( autochop_flag )
  { sprintf(msg,"AUTOCHOP %s\n\n",exact_real(autochop_length)); outstring(msg); }
  if ( web.homothety )
  { sprintf(msg,"HOMOTHETY %s\n\n",exact_real(homothety_target)); outstring(msg); }
  if ( match_id_flag ) outstring("KEEP_ORIGINALS\n\n");
  if ( autopop_flag )
     outstring("AUTOPOP\n\n");
  if ( immediate_autopop_flag )
     outstring("IMMEDIATE_AUTOPOP\n\n");
  if ( autopop_quartic_flag )
     outstring("AUTOPOP_QUARTIC\n\n");
  if ( effective_area_flag )
     outstring("EFFECTIVE_AREA\n\n"); 
  if ( boundary_curvature_flag )
     outstring("BOUNDARY_CURVATURE\n\n"); 
  if ( normal_curvature_flag )
     outstring("NORMAL_CURVATURE\n\n");
  if ( total_time != 0.0 )
     { sprintf(msg,"TOTAL_TIME %s\n\n",exact_real(total_time)); outstring(msg); }
  if ( runge_kutta_flag )
     outstring("RUNGE_KUTTA\n\n"); 
  if ( square_curvature_flag )
     { sprintf(msg,"SQUARE_CURVATURE: %s\n\n",exact_real(globals(square_curvature_param)->value.real)); outstring(msg); }
  if ( sqgauss_flag )
     { sprintf(msg,"SQUARE_GAUSSIAN_CURVATURE: %s\n\n",exact_real(globals(sqgauss_param)->value.real)); outstring(msg); }
  if ( mean_curv_int_flag )
     { sprintf(msg,"MEAN_CURVATURE_INTEGRAL: %s\n\n",exact_real(globals(mean_curvature_param)->value.real)); outstring(msg); }
  if ( web.wulff_flag )
     { sprintf(msg,"WULFF:      \"%s\"\n\n",web.wulff_name); outstring(msg); }
  if ( phase_flag )
     { sprintf(msg,"PHASEFILE \"%s\"\n\n",phase_file_name); outstring(msg); }
  if ( web.spring_constant != 1.0 )
     { sprintf(msg,"GAP_CONSTANT: %s\n\n",exact_real(web.spring_constant)); outstring(msg); }
  if ( web.area_norm_flag )
     { sprintf(msg,"AREA_NORMALIZATION \n\n"); outstring(msg); }
  if ( web.jiggle_flag )
     { sprintf(msg,"JIGGLE\n\n"); outstring(msg); }
  if ( web.temperature != 0.05 )
     { sprintf(msg,"TEMPERATURE: %s\n\n",exact_real(web.temperature)); outstring(msg); }
  if ( web.pressure != 0.0 )
     { sprintf(msg,"PRESSURE: %s\n\n",exact_real(web.pressure)); outstring(msg); }
  if ( web.maxscale != 1.0 )
     { sprintf(msg,"SCALE_LIMIT: %s\n\n",exact_real(web.maxscale)); outstring(msg); }
  if ( web.gauss1D_order != 3 )
     { sprintf(msg,"INTEGRAL_ORDER_1D: %d\n\n",web.gauss1D_order); outstring(msg); }
  if ( (web.dimension > 1) && (web.gauss2D_order != 6) )
     { sprintf(msg,"INTEGRAL_ORDER_2D: %d\n\n",web.gauss2D_order); outstring(msg); }
  if ( web.maxcon )
     { sprintf(msg,"CONSTRAINT_TOLERANCE: %s\n\n",exact_real(web.tolerance)); outstring(msg); }
  if ( web.symmetric_content )
     { sprintf(msg,"SYMMETRIC_CONTENT\n\n"); outstring(msg); }

/* Too many problems for too little use
  if ( loc_ordinal(web.zoom_v) >= 0 ) 
     { sprintf(msg,"ZOOM_VERTEX  %s\n\n",ELNAME(web.zoom_v)); outstring(msg); }
  if ( web.zoom_radius < 9000.0 )
     { sprintf(msg,"ZOOM_RADIUS  %2.15g\n\n",(DOUBLE)web.zoom_radius); outstring(msg); }
*/

  if ( klein_metric_flag ) { sprintf(msg,"KLEIN_METRIC\n\n"); outstring(msg); }
  if ( web.conformal_flag )
  { sprintf(msg,"CONFORMAL_METRIC\n"); outstring(msg); 
    /* metric expression */
    outstring(print_express(&web.metric[0][0],'X'));
    outstring("\n\n"); 
  }
  else if ( web.metric_flag && web.metric[0][0].root )
  { sprintf(msg,"METRIC\n"); outstring(msg); 
    /* metric expressions */
    for ( i = 0 ; i < SDIM ; i++ )
    { for ( j = 0 ; j < SDIM ; j++ )
      { outstring(" "); 
        outstring(print_express(&web.metric[i][j],'X'));
      }
      outstring("\n"); 
    }
    outstring("\n"); 
  }

  /* extra attributes for elements */
  did_section_title = 0;
  for ( e_type = VERTEX ; e_type <= FACETEDGE ; e_type++ )
  { struct extra *ex;
    for ( i = 0, ex = EXTRAS(e_type) ; 
                i < web.skel[e_type].extra_count ; i++, ex++ )
     { if ( !(ex->flags & DUMP_ATTR) ) continue;
       if ( !did_section_title )
       { outstring("\n//Extra attributes for elements\n");
         did_section_title = 1;
       }
       sprintf(msg,"\ndefine %s attribute %s %s",typenames[e_type], ex->name,
          datatype_name[ex->type]);
       for ( j = 0 ; j < ex->array_spec.dim ; j++)
          sprintf(msg+strlen(msg),"[%d]",ex->array_spec.sizes[j]);
       if ( ex->code.start ) 
          sprintf(msg+strlen(msg),
            " // function definition in READ section");
       strcat(msg,"\n");
       outstring(msg);       
     }
  }
  if ( did_section_title )
    outstring("\n");

  /* view matrix */
  outstring("VIEW_MATRIX \n");
  for ( i = 0 ; i <= SDIM ;i++ )
  { for ( j = 0 ; j <= SDIM ; j++ )
    { sprintf(msg,"%18s  ",exact_real(view[i][j]));
      outstring(msg); 
    }
    outstring("\n"); 
  }

  /* Clipping and slicing planes */
//  if ( clip_coeff_set_flag )
  if ( !(clip_coeff[0][0]==0.0 && clip_coeff[0][1]==0.0 && 
       clip_coeff[0][2]==0.0 && clip_coeff[0][3]==0.0) )
  { int maxclip = -1;
    // see what coefficients are non-default
    for ( i = 0 ; i < MAXCLIPS ; i++ )
      for ( j = 0 ; j <= SDIM ; j++ )
      { if ( (i==0) && (j==0) )
        { if ( clip_coeff[i][j] != 1.0 )
            maxclip = i;
        }
        else if ( clip_coeff[i][j] != 0.0 )
          maxclip = i;
      }
    if ( maxclip >= 0 )
    { outstring("clip_coeff = {");
      for ( i = 0 ; i <= maxclip ; i++ )
      { 
        if ( i > 0 ) outstring(",{");
        else outstring("{");
        for ( j = 0 ; j <= SDIM ; j++ )
        { sprintf(msg,"%8s",exact_real(clip_coeff[i][j]));
          outstring(msg);
          if ( j < SDIM )
             outstring(",");
        }
        outstring("}");
      }
      outstring("}\n\n");
    }

  }

  // see if slice_coeff needs to be printed
//  if ( slice_coeff_set_flag )
  if ( !(slice_coeff[0]==0.0 && slice_coeff[1]==0.0 && 
       slice_coeff[2]==0.0 && slice_coeff[3]==0.0) )
  { outstring("slice_coeff = {");
    for ( j = 0 ; j <= SDIM ; j++ )
    { sprintf(msg,"%8s",exact_real(slice_coeff[j]));
      outstring(msg);
      if ( j < SDIM )
        outstring(",");
    }
    outstring("}\n\n");
  }


  if ( mobility_flag ) /* after element attributes, since it can use them */
  { if ( mobility_tensor_flag )
    { outstring("MOBILITY_TENSOR\n"); 
      /* mobility tensor expressions */
      for ( i = 0 ; i < SDIM ; i++ )
      { for ( j = 0 ; j < SDIM ; j++ )
        { outstring(" "); 
          outstring(print_express(&mobility_tensor[i][j],'X'));
        }
        outstring("\n"); 
      }
      outstring("\n"); 
    }
    else
    { outstring("MOBILITY: ");
      outstring(print_express(&mobility_formula,'X'));
      outstring("\n\n"); 
    }
  }

  // unset method instance print flags
  for ( k = LOW_INST  ; k < meth_inst_count  ; k++ )
  { mi = METH_INSTANCE(k);
    mi->flags &= ~PRINTED_INST;
  }

  /* unattached instances, probably from compound quantities */
  for ( k = LOW_INST  ; k < meth_inst_count  ; k++ )
  { mi = METH_INSTANCE(k);
    if ( (mi->quants[0] >= 0) && !(GEN_QUANT(mi->quants[0])->flags & DEFAULT_QUANTITY) ) 
      continue; /* has a quantity */ 
    if ( mi->flags & (Q_DELETED|DEFAULT_INSTANCE|PRINTED_INST) )
       continue;
    list_method_instance(k);
    mi->flags |= PRINTED_INST; 
  }

  /* named quantities */
  for (  k = 0 ; k < gen_quant_count ; k++ )
  { q = GEN_QUANT(k);
    if ( q->flags & (DEFAULT_QUANTITY|Q_DELETED) ) continue;
    list_quantity(k);
   }

  if ( hessian_special_normal_expr[0].start )
  { outstring("\nhessian_special_normal_vector\n");
    for ( i = 0 ; i < SDIM ; i++ )
    { sprintf(msg,"c%d: ",i+1); outstring(msg);
      outstring(print_express(hessian_special_normal_expr+i,'x'));
      outstring("\n");
    }
    outstring("\n");
  }
  /* print boundary info */
  for ( i = 0 ; i < web.bdrymax ; i++ )
  { struct boundary * bdry = web.boundaries + i;
    if ( !(bdry->attr & IN_USE) ) continue;
    list_boundary(i);
  }


  /* print constraint info */
  for ( i = 0 ; i < web.maxcon ; i++ )
  { struct constraint *con = get_constraint(i);

    if ( !(con->attr & IN_USE) ) continue;
    list_constraint(i);

  } 

  /* windup */
  outfd = old_fd;
} /* end top_dump() */

/**********************************************************************
*
* function: dump_macros()
*
* purpose: print macros in dumpfile if keep_macros_flag
*
*/

void dump_macros()
{ int n;

  if ( !keep_macros_flag ) return;
  outstring("\n");
  for ( n = 0 ; n < macro_count ; n++ )
  { sprintf(msg,"#define %s ",macros[n].name);
     outstring(msg);
     outstring(macro_subs+macros[n].offset);
     outstring("\n");
  }
  outstring("\n");

} // end dump_macros()

/**********************************************************************
*
*  function: dump_method_specs()
*
*  purpose: list attributes of method instance
*/

void dump_method_specs(int meth)
{
  struct method_instance *mi = METH_INSTANCE(meth);
  int j;

  if ( mi->flags & GLOBAL_INST ) outstring(" global ");
  if ( mi->flags & IGNORE_CONSTR ) outstring(" ignore_constraints ");
  if ( mi->flags & IGNORE_FIXED ) outstring(" ignore_fixed ");
  if ( mi->flags2 & CALC_IN_3D ) outstring(" calculate_in_3d ");
  if ( mi->flags & ELEMENT_MODULUS_FLAG )
  {  outstring(" element_modulus ");
     outstring(EXTRAS(mi->type)[mi->elmodulus].name);
  }
  if ( mi->modulus != 1.0 )
     { 
        sprintf(msg," modulus %s ",exact_real(mi->modulus));
        outstring(msg);
     }
  if ( mi->flags & METH_PARAMETER_1 )
  { 
     sprintf(msg," parameter_1 %s ",exact_real(mi->parameter_1));
     outstring(msg);
  }
  if ( mi->flags2 & METH_PARAMETER_2 )
  {
     sprintf(msg," parameter_2 %s ",exact_real(mi->parameter_2));
     outstring(msg);
  }
  outstring("\n");
  if ( basic_gen_methods[mi->gen_method].spec_flags & SPEC_SCALAR )
    { outstring("scalar_integrand: ");
      outstring(print_express(mi->expr[0],'X'));
      outstring("\n");
    }
  if ( basic_gen_methods[mi->gen_method].spec_flags & SPEC_VECTOR )
    { outstring("vector_integrand: \n");
      for ( j = 0 ; j < SDIM ; j++ )
        { sprintf(msg,"Q%1d: ",j+1); outstring(msg); 
          outstring(print_express(mi->expr[j],'X'));
          outstring("\n");
        }
    }
  if ( basic_gen_methods[mi->gen_method].spec_flags & SPEC_KVECTOR )
    { sprintf(msg,"k_vector_order %d\nvector_integrand: \n",mi->vec_order);
      outstring(msg);
      for ( j = 0 ; j < (SDIM-mi->vec_order)*SDIM ; j++ )
        { sprintf(msg,"Q%1d: ",j+1); outstring(msg); 
          outstring(print_express(mi->expr[j],'X'));
          outstring("\n");
        }
    }
  if ( basic_gen_methods[mi->gen_method].spec_flags & SPEC_2FORM )
    { outstring("form_integrand: \n");
      for ( j = 0 ; j < (SDIM*(SDIM-1))/2 ; j++ )
        { sprintf(msg,"Q%1d: ",j+1); outstring(msg); 
          outstring(print_express(mi->expr[j],'X'));
          outstring("\n");
        }
    }
} /* end dump_method_specs() */

/*************************************************************************
*
* function: vertex_text()
*
* purpose: write one vertex definition to datafile
*
*/

static void vertex_text(
  vertex_id v_id,
  struct dumptext *t
)
{ int i;
  REAL *x;
  struct extra *ex;
  ATTR attr = get_vattr(v_id);
  vertex_id orig;
  if ( !valid_id(v_id) ) return;
  x = get_coord(v_id);
  if ( attr & BOUNDARY )
  { /* print boundary parameters */
    struct boundary *bdry = get_boundary(v_id);
    REAL *param = get_param(v_id);
    put_id(t,v_id,3,0);
    for ( i = 0 ; i < bdry->pcount ; i++ )
    { put_text(t,"  "); put_real(t,param[i],17); }
    put(t,"  boundary %s ",bdry->name);
    put_text(t," /* (");
    for ( i = 0; i < SDIM ; i++)
    { put_text(t," "); put_real(t,x[i],17); }
    put_text(t,") */");
  } /* end BOUNDARY parameters */
  else
  { /* print regular coordinates */
    { put_id(t,v_id,3,0); put_text(t," "); }
    for ( i = 0; i < SDIM ; i++)
      { put_text(t," "); put_real(t,x[i],17); }
  }
  if ( attr & CONSTRAINT )
  { conmap_t * conmap = get_v_constraint_map(v_id);
    struct constraint *con;
    put_text(t,"  constraints ");
    for ( i = 1 ; i <= (int)conmap[0] ; i++ )
    { con = get_constraint(conmap[i]);
      if ( !(con->attr & GLOBAL) )
      { if ( con->attr & NAMED_THING )
         { put(t,"%s ",con->name); }
        else
         { put(t,"%d ",conmap[i]&CONMASK); }
      }
    }
  }
  if ( attr & NEGBOUNDARY ) put_text(t," orientation -1 ");
  if ( attr & FIXED ) { put_text(t," fixed "); }
  if ( attr & HIT_PARTNER ) put_text(t," hit_partner ");
  if ( attr & AXIAL_POINT )
     { put_text(t," axial_point "); }
  if ( attr & BARE_NAKED )
     { put_text(t," bare "); }
  if ( attr & NO_HESSIAN_NORMAL_ATTR )
     put_text(t," no_hessian_normal ");

  orig = get_original(v_id);
  if ( valid_id(orig) && !equal_element(orig,v_id) )
  { put_text(t," original "); put_id(t,orig,0,0); }

  if ( elptr(v_id)->method_count )
  { struct method_instance *mi;
    int meth_offset = EXTRAS(VERTEX)[web.meth_attr[VERTEX]].offset;
    int *methlist = (int*)((char*)elptr(v_id) + meth_offset);
    for ( i = 0 ; i < (int)elptr(v_id)->method_count ; i++ )
      { mi = METH_INSTANCE(abs(methlist[i]));
        if ( GEN_QUANT(mi->quants[0])->flags & (DEFAULT_QUANTITY|Q_DELETED) )
          continue;
        if ( mi->flags & IMPLICIT_INSTANCE )
           put(t," %s ",GEN_QUANT(mi->quants[0])->name);
        else put(t," %s%c ",mi->name,methlist[i]<0?'-':' ');
      }
  }

  /* extra attributes */
  for ( i = 0, ex = EXTRAS(VERTEX) ; i < web.skel[VERTEX].extra_count;
              i++,ex++ )
    { char *at = get_v_extra(v_id,i);
      if ( !(ex->flags & DUMP_ATTR) ) continue;
      put_text(t," "); put_text(t,ex->name); put_text(t," ");
      put_attribute(t,ex,at);
    }

  put_text(t,"\n");
} /* end vertex_text() */

/***************************************************************************
*
* function: edge_text()
*
* purpose: write out one edge definition
*
*/

static void edge_text(
  edge_id e_id,
  struct dumptext *t,
  int listing  /* for the list command: with the length */
)
{ int i;
  ATTR attr;
  struct extra *ex;
  edge_id orig;
  if ( !valid_id(e_id) ) return;
  attr = get_eattr(e_id);

  put_id(t,e_id,3,0); put_text(t,"     ");
  if ( web.modeltype == LAGRANGE )
  {
      vertex_id *v = get_edge_vertices(e_id);
      int num = web.skel[EDGE].ctrlpts;
      for ( i = 0 ; i < num ; i++ )
        { put_id(t,v[i],3,0); put_text(t,"  "); }
  }
  else
  {
    if ( web.representation == SIMPLEX )
     { vertex_id *v = get_edge_vertices(e_id);
        for ( i = 0 ; i <= web.dimension-1 ; i++ )
          { put_id(t,v[i],3,0); put_text(t,"  "); }
     }
    else
    { put_id(t,get_edge_tailv(e_id),3,0); put_text(t,"  ");
      put_id(t,get_edge_headv(e_id),3,0); put_text(t,"    ");
    }
    if ( web.modeltype == QUADRATIC )
    { put_text(t,"  /*midpt*/ "); put_id(t,get_edge_midv(e_id),3,0); put_text(t," ");
    }
  }

  if ( web.torus_flag )
  { WRAPTYPE wrap = get_edge_wrap(e_id);
    WRAPTYPE w = wrap;
    int smallwrap = 1; /* whether can do with - * + */
    for ( i = 0 ; i < SDIM ; i++, w >>= TWRAPBITS )
      switch ( w & WRAPMASK  )
      {
          case  NEGWRAP: case  0:  case  POSWRAP: break;
          default :
             smallwrap = 0;
      }
    if ( !smallwrap )
    { put(t," wrap 0x%06lX\n",wrap);
    }
    else
     for ( i = 0 ; i < SDIM ; i++, wrap >>= TWRAPBITS )
      switch ( wrap & WRAPMASK  )
      {
          case  NEGWRAP : put_text(t," -");   break;
          case  0       : put_text(t," *");   break;
          case  POSWRAP : put_text(t," +");   break;
          default :
              sprintf(errmsg,"Bad wrap %lX on edge %s period %d\n",
                  wrap&WRAPMASK,ELNAME(e_id),i+1);
              kb_error(1005,errmsg,WARNING);
              put_text(t," bad");
            break;
      }
  }
  else if ( web.symmetry_flag )
  { WRAPTYPE wrap = get_edge_wrap(e_id);
    put(t," wrap %ld ",wrap);
  }
  if ( (attr & DENSITY) || ((web.representation==STRING) &&
                    (get_edge_density(e_id) != 1.0)))
    { put_text(t,"  density "); put_real(t,get_edge_density(e_id),0); put_text(t," "); }
  if ( attr & BOUNDARY )
     { struct boundary *bdry = get_edge_boundary(e_id);
       put(t,"  boundary %s ",bdry->name);
     }
  if ( attr & CONSTRAINT )
  { conmap_t * conmap = get_e_constraint_map(e_id);
    struct constraint *con;
    put_text(t,"  constraints ");
    for ( i = 1 ; i <= (int)conmap[0] ; i++ )
    { con = get_constraint(conmap[i]);
      if ( !(con->attr & GLOBAL) )
      { if ( con->attr & NAMED_THING )
         { put(t,"%s ",con->name); }
        else
         { put(t,"%d ",conmap[i]&CONMASK); }
      }
    }
  }

  if ( attr & NEGBOUNDARY ) put_text(t," orientation -1 ");
  if ( attr & FIXED )
      { put_text(t,"fixed "); }
  if ( attr & BARE_NAKED ) { put_text(t," bare "); }
  if ( attr & NO_REFINE ) put_text(t," no_refine ");
  if ( attr & NO_TRANSFORM ) put_text(t," no_transform ");
  if ( attr & NONCONTENT ) put_text(t," noncontent ");
  if ( get_edge_color(e_id)  != DEFAULT_EDGE_COLOR )
  { put(t," color %s ",COLORNAME(get_edge_color(e_id))); }
  if ( listing && (web.representation != SIMPLEX) )
  { calc_edge(e_id);
    put(t," /*length %g*/ ",(DOUBLE)get_edge_length(e_id));
  }
  if ( elptr(e_id)->method_count )
  { struct method_instance *mi;
    int meth_offset = EXTRAS(EDGE)[web.meth_attr[EDGE]].offset;
    int *methlist = (int*)((char*)elptr(e_id) + meth_offset);
    for ( i = 0 ; i < elptr(e_id)->method_count ; i++ )
      { int mm = methlist[i];
        mi = METH_INSTANCE(abs(mm));
        if ( mi->quants[0] >= 0 &&
          (GEN_QUANT(mi->quants[0])->flags & (DEFAULT_QUANTITY|Q_DELETED)) )
          continue;
        if ( mi->quants[0] >= 0 && (mi->flags & IMPLICIT_INSTANCE) )
           put(t,"%s%c ",GEN_QUANT(mi->quants[0])->name,(mm<0?'-':' '));
        else put(t,"%s%c ",mi->name,(mm<0?'-':' '));
      }
  }
  orig = get_original(e_id);
  if ( valid_id(orig) && !equal_element(orig,e_id) )
     { put_text(t," original "); put_id(t,orig,0,0); }

  /* extra attributes */
  for ( i = 0, ex = EXTRAS(EDGE) ; i < web.skel[EDGE].extra_count;
              i++,ex++ )
    { char *at = get_e_extra(e_id,i);
      if ( !(ex->flags & DUMP_ATTR) ) continue;
      if ( ex->array_spec.datacount == 0 ) continue;
      put_text(t," "); put_text(t,ex->name); put_text(t," ");
      put_attribute(t,ex,at);
    }

  put_text(t,"\n");
}  /* end edge_text() */

/***************************************************************************
*
* function: facet_text()
*
* purpose: write out one facet definition
*
*/

static void facet_text(
  facet_id f_id,
  struct dumptext *t
)
{ int i;
  int per_line = 0;
  edge_id e_id;
  facetedge_id fe;
  struct extra *ex;
  ATTR attr = get_fattr(f_id);
  facet_id orig;
  if ( !valid_id(f_id) ) return;
  { put_id(t,f_id,3,0); put_text(t,"  "); }
    if ( web.representation == SIMPLEX )
    { vertex_id *v = get_facet_vertices(f_id);
      int num;
      if (web.modeltype == LAGRANGE)
         num = binom_coeff(web.lagrange_order+web.dimension,web.dimension);
      else num = web.dimension+1;
      for ( i = 0 ; i < num ; i++ )
         { put_text(t," "); put_id(t,v[i],3,0); }
    }
    else
    { facetedge_id first_fe;
      fe = first_fe = get_facet_fe(f_id);
      if ( valid_id(fe) ) do
      { e_id = get_fe_edge(fe);
        put_text(t," "); put_id(t,e_id,0,1);

        per_line++;
        if ( per_line >= 10 )
        { put_text(t," \\\n              ");
          per_line = 0;
        }
        fe = get_next_edge(fe);
      } while ( valid_id(fe) && !equal_id(fe,first_fe) );
      if ( (web.modeltype == LAGRANGE) && (web.representation != STRING) )
      { int num = binom_coeff(web.lagrange_order+web.dimension,web.dimension);
        vertex_id *v = get_facet_vertices(f_id);
        put_text(t," vertices ");
        for ( i = 0 ; i < num ; i++ )
        { put_id(t,v[i],3,0); put_text(t," "); }
      }
    }
    if ( attr & BOUNDARY )
      { struct boundary *bdry = get_facet_boundary(f_id);
        put(t,"  boundary %s ",bdry->name);
      }
    if ( attr & CONSTRAINT )
      { conmap_t * conmap = get_f_constraint_map(f_id);
        struct constraint *con;
        put_text(t,"  constraints ");
        for ( i = 1 ; i <= (int)conmap[0] ; i++ )
        { con = get_constraint(conmap[i]);
          if ( !(con->attr & GLOBAL) )
          { if ( con->attr & NAMED_THING )
             { put(t,"%s ",con->name); }
            else
             { put(t,"%d ",conmap[i]&CONMASK); }
      }
        }
      }
    if ( attr & NEGBOUNDARY ) put_text(t," orientation -1 ");
    if ( attr & DENSITY )
    { put_text(t,"  density "); put_real(t,get_facet_density(f_id),0); put_text(t," "); }
    if ( attr & FIXED )  put_text(t," fixed " );
    if ( attr & NO_REFINE ) put_text(t," no_refine ");
    if ( attr & NO_TRANSFORM ) put_text(t," no_transform ");
    if ( attr & NONCONTENT ) put_text(t," noncontent ");
    if ( attr & NODISPLAY ) put_text(t," nodisplay");
    if ( phase_flag && (web.representation == STRING) )
     { put(t," phase %d ",get_f_phase(f_id)); }
    if ( get_facet_color(f_id) != DEFAULT_FACET_COLOR  )
     { put(t," color %s ",COLORNAME(get_facet_color(f_id)));
       }
    if ( get_facet_backcolor(f_id) !=  get_facet_color(f_id) )
     { put(t," backcolor %s ",COLORNAME(get_facet_backcolor(f_id)));
       }
    if ( opacity_attr )
    { put_text(t," opacity "); put_real(t,*(REAL*)get_extra(f_id,opacity_attr),0); put_text(t," ");
    }
    if ( elptr(f_id)->method_count )
    { struct method_instance *mi;
      int meth_offset = EXTRAS(FACET)[web.meth_attr[FACET]].offset;
      int *methlist = (int*)((char*)elptr(f_id) + meth_offset);
      int methcount = (int)elptr(f_id)->method_count;
      for ( i = 0 ; i < methcount ; i++ )
        { int mm = methlist[i];
          mi = METH_INSTANCE(abs(mm));
          if ( mi->quants[0] >= 0 &&
            (GEN_QUANT(mi->quants[0])->flags & (DEFAULT_QUANTITY|Q_DELETED)) )
             continue;
          if ( mi->quants[0] >= 0 && (mi->flags & IMPLICIT_INSTANCE) )
             put(t," %s%c ",GEN_QUANT(mi->quants[0])->name,(mm<0?'-':' '));
          else put(t," %s%c ",mi->name,(mm<0?'-':' '));
        }
    }
    put_text(t," /*area ");
    if ( !t->areas_known ) recalc_facet_area(f_id);
    put_short_real(t,(DOUBLE)fptr(f_id)->area);
    put_text(t,"*/");
    orig = get_original(f_id);
    if ( valid_id(orig) && !equal_element(orig,f_id) )
        { put_text(t," original "); put_id(t,orig,0,0); }

  /* extra attributes */
  for ( i = 0, ex = EXTRAS(FACET) ; i < web.skel[FACET].extra_count;
              i++,ex++ )
    { char *at = get_f_extra(f_id,i);
      if ( !(ex->flags & DUMP_ATTR) ) continue;
      if ( ex->array_spec.datacount == 0 ) continue;
      put_text(t," "); put_text(t,ex->name); put_text(t," ");
      put_attribute(t,ex,at);
    }

  put_text(t,"\n");
}  /* end facet_text() */

/*************************************************************************
*
* function: body_text()
*
* purpose: Write out definition of one body.
*
*/

static void body_text(
  body_id b_id,
  struct dumptext *t
)
{
  REAL den;
  int per_line = 0;
  facet_id startf,f_id;
  int i;
  struct extra *ex;
  REAL bvol;
  body_id orig;
  int maxcount = 2*web.skel[FACET].count;
  int count = 0;
  if ( !valid_id(b_id) ) return;
  /* make_bfacet_lists(); */
  put_id(t,b_id,3,0); put_text(t,"      ");
  startf = f_id = get_body_facet(b_id);
  while ( valid_id(f_id) )
  { put_text(t," "); put_id(t,f_id,0,1);
    per_line++;
    if ( per_line >= 10 )
    { put_text(t," \\\n          ");
      per_line = 0;
    }
    f_id = get_next_body_facet(f_id);
    if ( equal_id(f_id,startf) )
      break;
    if ( count++ > maxcount )
    { sprintf(errmsg,"Internal error: body %s facet list not closed.\n",
             ELNAME(b_id));
      kb_error(4221,errmsg,RECOVERABLE);
    }
  }
  bvol = get_body_volume(b_id);
  if ( get_battr(b_id) & FIXEDVOL )
    { put_text(t,"  volume "); put_real(t,get_body_fixvol(b_id),0);
      put_text(t,"  /*actual: "); put_real(t,bvol,0);
      put_text(t,"*/ lagrange_multiplier ");
      put_real(t,get_body_pressure(b_id),0); put_text(t," ");
    }

  if ( get_battr(b_id) & WANT_CENTEROFMASS )
    {
      put_text(t," centerofmass ");
    }

    if ( (get_body_volconst(b_id) != 0.0) )
      { put_text(t,"  volconst "); put_real(t,get_body_volconst(b_id),0); put_text(t," ");
        }

    if ( web.torus_flag && ((bvol > web.torusv) || (bvol < 0.0)) )
    { put_text(t,"  actual_volume "); put_real(t,bvol,0); put_text(t," ");
      }

    if ( get_battr(b_id) & PRESSURE )
      { put_text(t,"  pressure "); put_real(t,get_body_pressure(b_id),0); }
    den = get_body_density(b_id);
    if ( den != 0.0 || (get_battr(b_id) & DENSITY) )
         { put_text(t,"  density "); put_real(t,den,0); put_text(t," "); }
    if ( phase_flag && (web.representation == SOAPFILM) )
         { put(t," PHASE %d ",get_b_phase(b_id)); }
    orig = get_original(b_id);
    if ( valid_id(orig) && !equal_element(orig,b_id) )
    { put_text(t," original "); put_id(t,orig,0,0);
    }
    if ( elptr(b_id)->method_count )
    { struct method_instance *mi;
      int meth_offset = EXTRAS(BODY)[web.meth_attr[BODY]].offset;
      int *methlist = (int*)((char*)elptr(b_id) + meth_offset);
      for ( i = 0 ; i < (int)elptr(b_id)->method_count ; i++ )
      { mi = METH_INSTANCE(abs(methlist[i]));
        if ( mi->flags & IMPLICIT_INSTANCE )
          put(t,"%s ",GEN_QUANT(mi->quants[0])->name);
        else put(t,"%s%c ",mi->name,methlist[i]>0?' ':'-');
      }
    }

  /* extra attributes */
  for ( i = 0, ex = EXTRAS(BODY) ; i < web.skel[BODY].extra_count;
              i++,ex++ )
    { char *at = get_b_extra(b_id,i);
      if ( !(ex->flags & DUMP_ATTR) ) continue;
      if ( ex->array_spec.datacount == 0 ) continue;
      put_text(t," "); put_text(t,ex->name); put_text(t," ");
      put_attribute(t,ex,at);
    }

  put_text(t,"\n");

} /* end body_text() */

/*************************************************************************
*
* functions: vertex_dump(), edge_dump(), facet_dump(), body_dump()
*
* purpose: write one element definition, for the list commands
*/

static struct dumptext one_text;

static void write_one(FILE *fd)
{ FILE *old_fd = outfd;
  if ( one_text.length == 0 ) return;
  outfd = fd;
  outstring(one_text.s);
  outfd = old_fd;
} /* end write_one() */

void vertex_dump(vertex_id v_id, FILE *fd /* destination file */)
{ one_text.length = 0;
  vertex_text(v_id,&one_text);
  write_one(fd);
}

void edge_dump(edge_id e_id, FILE *fd /* destination file */)
{ one_text.length = 0;
  edge_text(e_id,&one_text,fd == outfd);
  write_one(fd);
}

void facet_dump(facet_id f_id, FILE *fd /* destination file */)
{ one_text.length = 0;
  facet_text(f_id,&one_text);
  write_one(fd);
}

void body_dump(body_id b_id, FILE *fd /* destination file */)
{ one_text.length = 0;
  body_text(b_id,&one_text);
  write_one(fd);
}

/*************************************************************************
*
* The elements of a dump.  The threads take pieces of the list in the order in
* which they are free, and the main thread writes the texts in the order of the
* elements, so the file does not depend on the number of threads.
*/

#define PIECE_ELEMENTS 1024
#define PIECES_PER_THREAD 4
static struct
{ element_id *id;          /* the elements of this round */
  int count;
  int id_alloc;
  int type;
  struct dumptext *piece;  /* the text of each PIECE_ELEMENTS of them */
  int pieces;
  volatile long next;      /* piece to be taken */
} dumpjob;

static void piece_text(int n)
{ struct dumptext *t = dumpjob.piece + n;
  int i = n*PIECE_ELEMENTS;
  int end = i + PIECE_ELEMENTS;

  if ( end > dumpjob.count ) end = dumpjob.count;
  t->length = 0;
  for ( ; i < end ; i++ )
    switch ( dumpjob.type )
    { case VERTEX: vertex_text(dumpjob.id[i],t); break;
      case EDGE:   edge_text(dumpjob.id[i],t,0); break;
      case FACET:  facet_text(dumpjob.id[i],t); break;
      case BODY:   body_text(dumpjob.id[i],t); break;
    }
  dumptext_line_ends(t);
} /* end piece_text() */

#ifdef THREADS
void thread_dump_text(void)
{ long n;
#ifdef _MSC_VER
  while ( (n = InterlockedIncrement(&dumpjob.next)-1) < dumpjob.pieces )
#else
  while ( (n = __atomic_fetch_add(&dumpjob.next,1,__ATOMIC_RELAXED))
              < dumpjob.pieces )
#endif
    piece_text((int)n);
} /* end thread_dump_text() */
#endif


static int readflag; /* whether READ section has been started */

/* A dump goes to a temporary file beside the target, which replaces the
   target only after every write, the flush and the close have succeeded. */
FILE *dumpfd;  /* outstring() does not flush it */
#ifdef _WIN32
#define DUMPCHAR wchar_t  /* so a UTF-8 name reaches the engine's files intact */
#else
#define DUMPCHAR char
#endif
static DUMPCHAR *dump_target; /* file to replace */
static DUMPCHAR *dump_temp;   /* being written; NULL if writing straight to a device */

/**************************************************************************
*
* function: dump_unwind()
*
* purpose: Abandon an unfinished dump. Called by kb_error() and my_exit(), so
*          that no error leaves output directed to the dump or a partial file.
*/

void dump_unwind(void)
{
  if ( dumpfd )
  { if ( outfd == dumpfd ) outfd = stdout;
    fclose(dumpfd);
    dumpfd = NULL;
  }
  if ( dump_temp )
  {
#ifdef _WIN32
    _wremove(dump_temp);
#else
    remove(dump_temp);
#endif
    free(dump_temp);
    dump_temp = NULL;
  }
  if ( dump_target ) { free(dump_target); dump_target = NULL; }
} // end dump_unwind()

/**************************************************************************
*
* function: dump_fail()
*
* purpose: Report a write, flush or close error, using errno.
*/

static void dump_fail(char *name)
{ int err = errno;
  int replacing = (dump_temp != NULL);

  dump_unwind();
  sprintf(errmsg,"Error writing dump file %.1000s: %.200s.\n%s",name,
     err ? strerror(err) : "write failed",
     replacing ? "No dump was saved. Any earlier file of that name is unchanged.\n" : "");
  kb_error(8746,errmsg,RECOVERABLE);
} // end dump_fail()

/**************************************************************************
*
* function: dump_open()
*
* purpose: Open dumpfd for writing a dump that will be called name.
*/

static void dump_open(char *name)
{ DUMPCHAR *base,*c;
  char tempname[20];
  int fd = -1;
  int k;
  int device = 0;  /* existing target that is not an ordinary file */
  static int serial;
#ifndef _WIN32
  struct stat st;
  int exists = (stat(name,&st) == 0);
#endif

  dump_unwind();
  errno = 0;
#ifdef _WIN32
  { HANDLE h;
    /* the bridge engine takes UTF-8 names, the CLI names in the ANSI code page */
#ifdef EVOLVER_BRIDGE
    UINT page = CP_UTF8;
#else
    UINT page = CP_ACP;
#endif
    int len = MultiByteToWideChar(page,MB_ERR_INVALID_CHARS,name,-1,NULL,0);
    if ( len ) dump_target = (wchar_t*)calloc(len,sizeof(wchar_t));
    if ( !dump_target ||
         !MultiByteToWideChar(page,MB_ERR_INVALID_CHARS,name,-1,dump_target,len) )
      goto cannot_open;
    h = CreateFileW(dump_target,GENERIC_WRITE,
         FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,NULL,
         OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if ( h == INVALID_HANDLE_VALUE )
    { if ( GetLastError() != ERROR_FILE_NOT_FOUND ) goto cannot_open; }
    else
    { DWORD attr = GetFileAttributesW(dump_target);
      device = (GetFileType(h) != FILE_TYPE_DISK);
      if ( !device && (attr != INVALID_FILE_ATTRIBUTES)
             && (attr & FILE_ATTRIBUTE_REPARSE_POINT) )
      { /* replace the file a link points to, not the link */
        DWORD size = GetFinalPathNameByHandleW(h,NULL,0,0);
        wchar_t *final = size ? (wchar_t*)calloc(size+1,sizeof(wchar_t)) : NULL;
        if ( !final || !GetFinalPathNameByHandleW(h,final,size+1,0) )
        { free(final); CloseHandle(h); goto cannot_open; }
        free(dump_target); dump_target = final;
      }
      CloseHandle(h);
    }
  }
#else
  if ( exists )
  { device = !S_ISREG(st.st_mode);
    if ( !device )
    { if ( access(name,W_OK) != 0 ) goto cannot_open;
      /* replace the file a link points to, not the link */
      dump_target = realpath(name,NULL);
      if ( !dump_target ) goto cannot_open;
    }
  }
#endif
  if ( device )
  { dumpfd = fopen(name,"w");
    if ( dumpfd == NULL ) goto cannot_open;
    return;
  }

#ifndef _WIN32
  if ( !dump_target )
  { dump_target = (char*)calloc(strlen(name)+1,1);
    if ( !dump_target ) goto cannot_open;
    strcpy(dump_target,name);
  }
#endif
  /* A short name in the same directory, so length limits that admit the
     target admit this too, and the rename stays on one volume. */
  for ( k = 0 ; dump_target[k] ; ) k++;
  dump_temp = (DUMPCHAR*)calloc(k+sizeof(tempname),sizeof(DUMPCHAR));
  if ( !dump_temp ) goto cannot_open;
  memcpy(dump_temp,dump_target,k*sizeof(DUMPCHAR));
  for ( base = c = dump_temp ; *c ; c++ )
    if ( *c == '/'
#ifdef _WIN32
         || *c == '\\' || *c == ':'
#endif
       ) base = c+1;
  for ( k = 0 ; (k < 1000) && (fd < 0) ; k++ )
  { int j;
    sprintf(tempname,"ev%05x.tmp",
       (unsigned int)(((unsigned int)getpid()*31u + (unsigned int)serial++) & 0xFFFFF));
    j = 0;
    do base[j] = (DUMPCHAR)tempname[j]; while ( tempname[j++] );
#ifdef _WIN32
    fd = _wopen(dump_temp,_O_WRONLY|_O_CREAT|_O_EXCL|_O_TEXT,_S_IREAD|_S_IWRITE);
#else
    fd = open(dump_temp,O_WRONLY|O_CREAT|O_EXCL,0666);
#endif
    if ( (fd < 0) && (errno != EEXIST) ) break;
  }
  if ( fd < 0 )
  { free(dump_temp); dump_temp = NULL; /* not ours to remove */
    goto cannot_open;
  }
#ifdef _WIN32
  dumpfd = _fdopen(fd,"w");
  if ( dumpfd == NULL ) { _close(fd); goto cannot_open; }
#else
  if ( exists && fchmod(fd,st.st_mode & 07777) != 0 )
    errno = 0;  /* the permissions are a nicety */
  dumpfd = fdopen(fd,"w");
  if ( dumpfd == NULL ) { close(fd); goto cannot_open; }
#endif
  return;

cannot_open:
  dump_unwind();
  sprintf(errmsg,"Cannot open file %.1000s.\n",name);
  kb_error(1006,errmsg,RECOVERABLE);
} // end dump_open()

/**************************************************************************
*
* function: dump_commit()
*
* purpose: Finish the file and put it in place of the target.
*/

static void dump_commit(char *name)
{ FILE *fd = dumpfd;
  int ok;

  if ( ferror(dumpfd) ) dump_fail(name);
  errno = 0;
  if ( fflush(dumpfd) != 0 ) dump_fail(name);
  if ( dump_temp )
  { /* some file systems report a failed write only here or at close */
#ifdef _WIN32
    if ( _commit(_fileno(dumpfd)) != 0 ) dump_fail(name);
#else
    if ( fsync(fileno(dumpfd)) != 0 ) dump_fail(name);
#endif
  }
  dumpfd = NULL;  /* closed even if fclose() reports an error */
  if ( fclose(fd) != 0 ) dump_fail(name);

  if ( dump_temp )
  {
#ifdef _WIN32
    int tries;
    /* a virus scanner or indexer can hold the file briefly */
    for ( tries = 0 ; ; tries++ )
    { DWORD err;
      ok = MoveFileExW(dump_temp,dump_target,
             MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
      if ( ok || (tries >= 20) ) break;
      err = GetLastError();
      if ( (err != ERROR_SHARING_VIOLATION) && (err != ERROR_ACCESS_DENIED) )
        break;
      Sleep(50);
    }
#else
    ok = (rename(dump_temp,dump_target) == 0);
#endif
    if ( !ok )
    { dump_unwind();
      sprintf(errmsg,"Cannot replace dump file %.1000s; it may be open in another program.\n%s",
         name,"No dump was saved. The earlier file is unchanged.\n");
      kb_error(8747,errmsg,RECOVERABLE);
    }
    free(dump_temp); dump_temp = NULL; /* renamed, so nothing to remove */
  }
  dump_unwind();
} // end dump_commit()

/**************************************************************************
*
* function: toggle_save()
*
* purpose: write ON toggle state to standard output (which has been 
*          redirected for dump purposes)
*
*/

void toggle_save(char *togglename)
{ if ( readflag == 0 ) { outstring("\nread\n"); readflag = 1; }
  sprintf(msg,"%s on\n",togglename);
  outstring(msg);

} // end toggle_save()

/**************************************************************************
*
* function: toggle_save_off()
*
* purpose: write OFF toggle state to standard output (which has been 
*          redirected for dump purposes)
*
*/

void toggle_save_off(char *togglename) 
{ if ( readflag == 0 ) { outstring("\nread\n"); readflag = 1; }
  sprintf(msg,"%s off\n",togglename);
  outstring(msg);
} // end toggle_save_off()

/***********************************************************************
*
* function: dump_elements()
*
* purpose: write all elements of a type to dumpfd
*/

static void dump_elements(int type, char *name)
{ static int piece_alloc;
  element_id id = web.skel[type].used;
  int threads = 1;
  int areas_known = 0;
  int round,i;

#ifdef THREADS
  if ( type != BODY ) threads = threads_for_text(web.skel[type].count);
#endif
  if ( threads*PIECES_PER_THREAD > piece_alloc )
  { struct dumptext *p = realloc(dumpjob.piece,
                       threads*PIECES_PER_THREAD*sizeof(struct dumptext));
    if ( p == NULL )
      kb_error(8791,"Out of memory for the text of a dump.\n",RECOVERABLE);
    dumpjob.piece = p;
    memset(p+piece_alloc,0,
      (threads*PIECES_PER_THREAD-piece_alloc)*sizeof(struct dumptext));
    piece_alloc = threads*PIECES_PER_THREAD;
  }
  round = threads*PIECES_PER_THREAD*PIECE_ELEMENTS;
  if ( type == BODY ) round = 1;  /* a body lists all its facets */
  if ( round > dumpjob.id_alloc )
  { element_id *p = realloc(dumpjob.id,round*sizeof(element_id));
    if ( p == NULL )
      kb_error(8792,"Out of memory for the text of a dump.\n",RECOVERABLE);
    dumpjob.id = p;
    dumpjob.id_alloc = round;
  }

  /* Only the plain area of a facet can be calculated in any thread */
  if ( (type == FACET) && (threads > 1) && (everything_quantities_flag ||
       ((web.representation == SOAPFILM) && (web.metric_flag ||
         ((calc_facet_energy != facet_energy_l)
             && (calc_facet_energy != facet_energy_q))))) )
  { facet_id f_id;
    MFOR_ALL_FACETS(f_id) recalc_facet_area(f_id);
    areas_known = 1;
  }

  dumptext_init();
  dumpjob.type = type;
#ifdef _WIN32
  /* The texts have the line ends already.  In text mode, the library would
     write them in blocks of a few kilobytes. */
  if ( fflush(dumpfd) != 0 ) dump_fail(name);
  _setmode(_fileno(dumpfd),_O_BINARY);
#endif
  while ( valid_id(id) )
  { dumpjob.count = 0;
    while ( valid_id(id) && (dumpjob.count < round) )
    { if ( elptr(id)->attr & ALLOCATED ) dumpjob.id[dumpjob.count++] = id;
      id = elptr(id)->forechain;
    }
    dumpjob.pieces = (dumpjob.count+PIECE_ELEMENTS-1)/PIECE_ELEMENTS;
    dumpjob.next = 0;
    for ( i = 0 ; i < dumpjob.pieces ; i++ )
      dumpjob.piece[i].areas_known = areas_known;
#ifdef THREADS
    if ( (threads > 1) && (dumpjob.pieces > 1) )
      thread_launch(TH_DUMP_TEXT,type);
    else
#endif
      for ( i = 0 ; i < dumpjob.pieces ; i++ ) piece_text(i);

    for ( i = 0 ; i < dumpjob.pieces ; i++ )
    { struct dumptext *t = dumpjob.piece + i;
      fwrite(t->s,1,t->length,dumpfd);
      if ( ferror(dumpfd) ) dump_fail(name);
    }
  }
#ifdef _WIN32
  if ( fflush(dumpfd) != 0 ) dump_fail(name);
  _setmode(_fileno(dumpfd),_O_TEXT);
#endif
} /* end dump_elements() */

/***********************************************************************
*
* function: do_dump()
*
* purpose: dump whole datafile.  Open file, call section dumps.
*
*/
void do_dump(char *name)
{
  char defaultname[DUMPNAMESIZE];
  int old_quiet = quiet_flag;

  quiet_flag = 0;  /* so outstring actually produces output */

  if ( name == NULL )
    { default_dump_name(defaultname);
      name = defaultname;
    }

  outstring("Dumping to "); outstring(name); outstring(".\n");
  dump_open(name);
  setvbuf(dumpfd,NULL,_IOFBF,1<<18);

  fprintf(dumpfd,"// %s: Dump of structure.\n\n",name); 

  top_dump(dumpfd);
  if ( ferror(dumpfd) ) dump_fail(name);

  /* vertex dump */
  fputs("\nvertices        /*  coordinates  */    \n",dumpfd);
  dump_elements(VERTEX,name);
     
  /* edge dump */
  fputs("\nedges  \n",dumpfd);
  dump_elements(EDGE,name);

  /* facet dump */
  if ( web.representation == SIMPLEX )
     fputs("\nfaces    /* vertex set */      \n",dumpfd);
  else
     fputs("\nfaces    /* edge loop */      \n",dumpfd);
  dump_elements(FACET,name);

  /* body dump */
  #ifndef MPI_EVOLVER
//  calc_content(Q_FIXED|Q_INFO|Q_ENERGY|Q_CONSERVED);
  #endif
  fputs("\nbodies  /* facets */\n",dumpfd);
  dump_elements(BODY,name);

  bottom_dump(dumpfd);

  dump_commit(name);
  quiet_flag = old_quiet;
} /* end do_dump() */

/********************************************************************
*
* function: list_proc()
*
* purpose: list one procedure, recursing if necessary for
*             dependencies.
*/
void list_proc(
  struct global *g,     /* global variable of procedure */
  int level /* for recursion depth check */
  )
{ struct expnode *ex = &g->value.proc;
  struct treenode *node;
  int pp;

  g->attr.procstuff.proc_timestamp = proc_timestamp;
  if ( level > web.global_count ) 
  { sprintf(errmsg,"'%s' involved in cyclic definition.\n",g->name);
     kb_error(1007,errmsg,WARNING);
  }
  else
  {
    /* check dependencies */
    for ( node = ex->start ; node != ex->root ; node ++  )
      if ( node->type == PROCEDURE_NODE )
      { pp = node->op1.name_id;
        if ( globals(pp)->attr.procstuff.proc_timestamp < proc_timestamp )
            list_proc(globals(pp),level+1);
      }
  }

  /* print */
  if ( g->flags & PERMANENT )
    sprintf(msg,"%s ::= ",g->name);
  else sprintf(msg,"%s := ",g->name);
  outstring(msg);
  if ( g->value.proc.root==NULL )
      outstring("{}");
  else
  { if ( g->value.proc.root->type != COMMAND_BLOCK_NODE )
      outstring("{"); 
    outstring(print_express(&g->value.proc,'X'));
    if ( g->value.proc.root->type != COMMAND_BLOCK_NODE )
      outstring("}");
  }
  outstring("\n");
  g->attr.procstuff.proc_timestamp = proc_timestamp;
} /* end list_proc() */

/********************************************************************
*
* function: list_function()
*
* purpose: list one procedure, recursing if necessary for
*             dependencies.
*/
void list_function(struct global *g)
{ 
  if ( g->value.proc.root == NULL )
  { outstring("// ");
    outstring(g->name);
    outstring(" body definition has not been executed yet.\n\n");
  }
  else
  { outstring(print_express(&g->value.proc,'X'));
    outstring("\n\n");
  }
} /* end list_function() */

/********************************************************************
*
* function: list_procedure()
*
* purpose: list one procedure,
*/
void list_procedure(struct global *g)
{ if ( g->value.proc.root == NULL )
  { outstring("// ");
    outstring(g->name);
    outstring(" body definition has not been executed yet.\n\n");
  }
  else
  { outstring(print_express(&g->value.proc,'X'));
    outstring("\n\n");
  }
} /* end list_procedure() */

/********************************************************************
*
* function: list_function_proto()
*
* purpose: list one function prototype
*/
void list_function_proto(struct global *g)
{ 
  struct expnode ex = g->value.proc;  /* copy, since will modify */
  if ( !ex.root ) 
      return;
  outstring("function ");
  outstring(datatype_name[ex.root->op4.ret_type]);
  outstring(" ");
  outstring(g->name);
   if ( ex.root == NULL )
    outstring("();  // definition has not been executed yet.\n");
  else
  { outstring("(");
    ex.root += ex.root->left; /* so just does function head */
    outstring(print_express(&ex,'X'));
    outstring(");\n");
  }
} /* end list_function() */

/********************************************************************
*
* function: list_procedure_proto()
*
* purpose: list one procedure prototype.
*/
void list_procedure_proto(struct global *g)
{ 
  struct expnode ex = g->value.proc;
  outstring("procedure ");
  outstring(g->name);
  if ( g->attr.procstuff.argcount == 0 ) 
  { if ( g->flags & PROCEDURE_NAME )
       outstring("();\n"); 
    else outstring("\n");
    return;
  }
  if ( ex.root == NULL )
    outstring("(); // definition has not been executed yet.\n");
  else
  { outstring("(");
    ex.root += ex.root->left; /* so just does procedure head */
    outstring(print_express(&ex,'X'));
    outstring(");\n");
  }
} /* end list_procedure_proto() */

/*********************************************************************
*
* function: list_top_procedures()
*
* purpose: list argument-style functions and procedures in top of datafile. 
*          Note this lists globals of type FUNCTION_NAME and PROCEDURE_NAME.
*          Only fully does those originally declared in top section.
*          For SUBROUTINE, see list_procedures().
*
*/
void list_top_procedures(int mode /* LIST_PROTO or LIST_FULL */)
{ int i; 
  int protoflag = 0; /* whether printed prototype comment */

  proc_timestamp++;

  /* prototypes */
  if ( mode == LIST_PROTO )
  for ( i = 0 ; i < web.global_count ; i++ )
  {
    if ( globals(i)->flags & FUNCTION_NAME ) 
    { if ( protoflag == 0 )
      { outstring("\n// Function and procedure prototypes\n");
        protoflag = 1;
      }
      list_function_proto(globals(i));
    }
    if ( globals(i)->flags & PROCEDURE_NAME ) 
    { if ( protoflag == 0 )
      { outstring("\n// Function and procedure prototypes\n");
        protoflag = 1;
      }
      list_procedure_proto(globals(i));
    }
  }
  if ( protoflag )
    outstring("// End prototypes\n\n");

  if ( mode == LIST_PROTO )
    return;

  /* full function definitions */
  for ( i = 0 ; i < web.global_count ; i++ )
  { int flags = globals(i)->flags;
    if ( (flags & FUNCTION_NAME) && (flags & IN_DATAFILE_TOP) ) 
        list_function(globals(i));
    if ( (flags & PROCEDURE_NAME) && (flags & IN_DATAFILE_TOP) ) 
        list_procedure(globals(i));
  }

} /* end list_top_procedures() */

/*********************************************************************
*
* function: list_procedures()
*
* purpose: list defined procedures 
*          Note this lists globals of type SUBROUTINE.
*
*/
void list_procedures(int mode /* LIST_PROTO or LIST_FULL */)
{ int i; 
  int perm_comment_flag = 0;
  int witharg_comment_flag = 0;
  int without_comment_flag = 0;
  int forward_comment_flag = 0;
  int redefheader;

  proc_timestamp++;

  /* redefined single letters dummy defs (i.e. forward decls) */
  redefheader = 0;
  if ( mode != LIST_PROTO )
   for ( i = 0 ; i < 128 ; i++ )
     if ( single_redefine[i].start )
     { 
        if ( !redefheader )
        { outstring("// Redefined single letter commands forward declarations: \n");
          redefheader = 1;
        }
        sprintf(msg,"%c :::= {} \n",i);
        outstring(msg);
     }


  if ( mode != LIST_PROTO )
  { 
    /* function definition forward decls */
    for ( i = 0 ; i < web.global_count ; i++ )
    { if ( globals(i)->flags & SUBROUTINE ) 
      { 
        if ( !forward_comment_flag )
        { outstring("//Procedures and functions forward declarations:\n");
          forward_comment_flag = 1;
        }
        sprintf(msg,"%s := {}\n",globals(i)->name);
        outstring(msg);
      }
     
    }
  
    for ( i = 0 ; i < web.perm_global_count ; i++ )
    { if ( perm_globals(i)->flags & SUBROUTINE ) 
      { if ( !perm_comment_flag )
        { outstring("// Permanent procedures and functions:\n");
          perm_comment_flag = 1;
        }
        sprintf(msg,"%s ::= {}\n",perm_globals(i)->name);
        outstring(msg);
      }
    }
  }

  /* full function definitions */
   for ( i = 0 ; i < web.global_count ; i++ )
  { if ( globals(i)->flags & SUBROUTINE ) 
      if ( globals(i)->attr.procstuff.proc_timestamp < proc_timestamp )
        { 
          if ( !without_comment_flag )
          { outstring("// Procedures without arguments:\n");
            without_comment_flag = 1;
          }
          if ( mode == LIST_PROTO )
            list_procedure_proto(globals(i)); 
          else
             list_proc(globals(i),0);
        }
  }

  for ( i = 0 ; i < web.perm_global_count ; i++ )
  { if ( perm_globals(i)->flags & SUBROUTINE ) 
    { if ( !perm_comment_flag )
      { outstring("// Permanent procedures and functions:\n");
        perm_comment_flag = 1;
      }
      if ( mode == LIST_PROTO )
        list_procedure_proto(perm_globals(i));
      else 
        list_proc(perm_globals(i),0);
    }
  }

  /* full function definitions */
  for ( i = 0 ; i < web.global_count ; i++ )
  { int flags = globals(i)->flags; 
    if ( (flags & FUNCTION_NAME) && !(flags & IN_DATAFILE_TOP) ) 
    { 
      if ( !witharg_comment_flag )
      { outstring("// Procedures and functions with argument lists:\n");
        witharg_comment_flag = 1;
      }
      if ( mode == LIST_PROTO )
        list_function_proto(globals(i));
      else 
        list_function(globals(i));
    }
    if ( (flags & PROCEDURE_NAME) && !(flags & IN_DATAFILE_TOP) ) 
    { 
      if ( !witharg_comment_flag )
      { outstring("// Procedures and functions with argument lists:\n");
        witharg_comment_flag = 1;
      }
      if ( mode == LIST_PROTO )
        list_procedure_proto(globals(i));
      else 
        list_procedure(globals(i));
    }
  }

  /* redefined single letters */
  redefheader = 0;
  for ( i = 0 ; i < 128 ; i++ )
     if ( single_redefine[i].start )
     { 
        if ( !redefheader )
        { outstring("// Redefined single letter commands: \n");
          redefheader = 1;
        }
        if ( mode == LIST_PROTO )
        { sprintf(msg,"%c",i);
          outstring(msg);
        }
        else
        { sprintf(msg,"%c :::= ",i);
          outstring(msg);
          if ( single_redefine[i].root->type != COMMAND_BLOCK_NODE )
            outstring("{"); 
          outstring(print_express(&single_redefine[i],'X'));
          if ( single_redefine[i].root->type != COMMAND_BLOCK_NODE )
            outstring("}"); 
        }
        outstring("\n");
     }
} /* end list_procedures() */

/****************************************************************************
*
* function: bottom_dump()
*
* purpose: print info at bottom of fe dump file.
*          Called also by bottominfo command.
*/

void bottom_dump(FILE *fd)
{ int i;
  FILE *old_fd = outfd;
  int e_type;

  outfd = fd;
  readflag = 0;

  outstring("\nread\n"); readflag = 1;

  /* string variables */
  for ( i = 0 ; i < web.global_count ; i++ )
  { struct global *g = globals(i);
    if ( g->flags & STRINGVAL )
    { sprintf(msg,"%s := ",g->name);
      convert_string(g->value.string,msg+strlen(msg),msgmax-100);
      strcat(msg,"\n");
      outstring(msg);
    }
  }  
  
  /* "no_dump" global variables */
  for ( i = 0 ; i < web.global_count ; i++ )
  { struct global *g = globals(i);
    if ( !(g->flags2 & NO_DUMP_BIT) ) continue;
    if ( (g->flags & ORDINARY_PARAM) &&
          !(g->flags & (INTERNAL_NAME|QUANTITY_TYPES)) )
      { sprintf(msg,"%s ",g->name); 
        outstring(msg); 
         sprintf(msg,":= %s; ",exact_real(g->value.real));
         outstring(msg); 
         if ( g->attr.varstuff.delta != OPTPARAM_DELTA 
           && g->attr.varstuff.delta != 0.0 )
         {
            sprintf(msg,"%s.pdelta = %s; ",g->name,exact_real(g->attr.varstuff.delta));
            outstring(msg); 
         }
         if ( save_pscale(g) )
         {
            sprintf(msg,"%s.pscale = %s ",g->name,exact_real(g->attr.varstuff.pscale));
            outstring(msg); 
         }
         outstring("\n"); 
      }
      else if ( g->flags & ARRAY_PARAM )        
      { struct array *a = g->attr.arrayptr;
        if ( !(g->flags & INTERNAL_NAME) )
          if ( a )  /* declaration might not have been executed */
          { int j;
            sprintf(msg,"define %s",g->name);
            strcat(msg," ");
            strcat(msg,datatype_name[g->type]);
            for ( j = 0 ; j < a->dim ; j++ )
              sprintf(msg+strlen(msg),"[%d]",a->sizes[j]);
            outstring(msg);
            outstring("\n");
            sprintf(msg,"%s = \n",g->name);
            print_array(a,NULL,PRINT_DUMP);
            outstring("\n");
          }
      }
   }

  /* extra attributes with function definitions */
  for ( e_type = VERTEX ; e_type <= FACETEDGE ; e_type++ )
  { struct extra *ex;
     for ( i = 0, ex = EXTRAS(e_type) ; 
                i < web.skel[e_type].extra_count ; i++, ex++ )
     { int k;
       if ( !(ex->flags & DUMP_ATTR) ) continue;
       if ( !ex->code.start )  continue;
        sprintf(msg,"\ndefine %s attribute %s %s",typenames[e_type], ex->name,
          datatype_name[ex->type]);
        for ( k = 0 ; k < ex->array_spec.dim ; k++ )
          sprintf(msg+strlen(msg),"[%d]",ex->array_spec.sizes[k]);
        outstring(msg);
        outstring(" function \n  { ");
        outstring(print_express(&ex->code,'X'));
        outstring(" }\n");
     }
  }

  /* misc state saving */
  outstring("\n");
  switch(torus_display_mode)
  { case TORUS_RAW_MODE: outstring("raw_cells\n"); break;
    case TORUS_CLIPPED_MODE: outstring("clipped\n"); break;
    case TORUS_CONNECTED_MODE: outstring("connected\n"); break;
  }
  if ( window_aspect_ratio != 0.0 )
  { sprintf(msg,"window_aspect_ratio := %18s\n",exact_real(window_aspect_ratio));
    outstring(msg);
  }
  if ( clip_view_flag )
    toggle_save("clip_view");
  
  if ( view_transforms_unique_point_flag )
  { toggle_save("view_transforms_use_unique_point");
    for ( i = 0 ; i < SDIM ; i++ )
    { sprintf(msg,"  view_transforms_unique_point[%d] := %18s\n",i+1,exact_real(view_transforms_unique_point[i]));
      outstring(msg);
    }
  }
  if ( slice_view_flag ) toggle_save("slice_view");
  if ( visibility_test ) toggle_save("visibility_test");
  if ( K_altitude_flag ) toggle_save("K_altitude_mode");
  if ( full_bounding_box_flag ) toggle_save("full_bounding_box");
  if ( force_edgeswap_flag ) toggle_save("force_edgeswap");
  if ( gridflag > 0 ) toggle_save("ps_gridflag");
  if ( gridflag == 0 ) toggle_save_off("ps_gridflag");
  if ( septum_flag > 0 ) toggle_save("septum_flag");
  if ( septum_flag == 0 ) toggle_save_off("septum_flag");
  if ( user_thickness_flag )
  { sprintf(msg,"thickness := %s\n",exact_real(thickness)); outstring(msg); }
  if ( hessian_slant_cutoff != 0.0 ) 
  { sprintf(msg,"hessian_slant_cutoff := %s\n",exact_real(hessian_slant_cutoff)); outstring(msg); }
  if ( everything_quantities_flag ) outstring("convert_to_quantities\n");
  if ( bezier_flag ) outstring("bezier_basis on\n");
  if ( conj_grad_flag ) toggle_save("conj_grad");
  if ( quantities_only_flag && !everything_quantities_flag) 
      toggle_save("quantities_only");
  if ( !ribiere_flag ) toggle_save_off("ribiere");
  if ( assume_oriented_flag ) toggle_save("assume_oriented");
  if ( view_4D_flag ) toggle_save("view_4D");
  if ( kusner_flag ) toggle_save("kusner");
  if ( estimate_flag ) toggle_save("estimate");
  if ( unit_normal_flag || (deturck_factor != 1.0) )
  { /* turns deturck on; "deturck on" would ask for the weight */
    sprintf(msg,"deturck_factor := %s\n",exact_real(deturck_factor));
    outstring(msg);
    if ( !unit_normal_flag ) toggle_save_off("deturck");
  }
  /* the DIFFUSION line in the top section turns diffusion on */
  if ( !web.diffusion_flag && (web.diffusion_const != 0.0) )
    toggle_save_off("diffusion");
  if ( web.scale_scale != 1.0 )
  { sprintf(msg,"scale_scale := %s\n",exact_real(web.scale_scale));
    outstring(msg);
  }
  if ( sqgauss_flag ) toggle_save("sqgauss");
  if ( autopop_flag ) toggle_save("autopop");
  if ( autochop_flag ) toggle_save("autochop");
  if ( circular_arc_flag ) toggle_save("circular_arc_draw");
  if ( rgb_colors_flag ) toggle_save("rgb_colors");
  if ( kraynikpopedge_flag ) toggle_save("kraynikpopedge");
  if ( !kraynikpopvertex_flag ) toggle_save_off("kraynikpopvertex");
  if ( !edgeshow_flag ) toggle_save_off("show_all_edges");
  if ( quiet_flag ) toggle_save("quiet");
  if ( augmented_hessian_flag > 0 ) toggle_save("augmented_hessian");
  if ( augmented_hessian_flag == 0 ) toggle_save_off("augmented_hessian");
  if ( hessian_special_normal_flag ) toggle_save("hessian_special_normal");
  if ( !hessian_quiet_flag ) toggle_save_off("hessian_quiet");
  if ( quiet_go_flag ) toggle_save("quietgo");
  if ( old_area_flag ) toggle_save("old_area");
  if ( approx_curve_flag ) toggle_save("approx_curv");
  if ( runge_kutta_flag ) toggle_save("runge_kutta");
  if ( check_increase_flag ) toggle_save("check_increase");
  if ( web.area_norm_flag ) toggle_save("area_normalization");
  if ( web.norm_check_flag ) /* after the toggle, which clears it */
  { sprintf(msg,"normal_change_limit := %s\n",exact_real(web.norm_check_max));
    outstring(msg);
  }
  if ( conf_edge_curv_flag ) toggle_save("conf_edge");
  if ( effective_area_flag ) toggle_save("effective_area");
  if ( web.torus_body_flag ) toggle_save("connected");
  if ( web.torus_clip_flag ) toggle_save("clipped");
  if ( thickenflag ) toggle_save("thicken");
  if ( !innerflag ) toggle_save_off("show_inner");
  if ( !outerflag ) toggle_save_off("show_outer");
  if ( cmapname[0] )
  { strcpy(msg,"colorfile := ");
    convert_string(cmapname,msg+strlen(msg),msgmax-100);
    strcat(msg,"\n");
    outstring(msg);
  }
  if ( colorflag ) toggle_save("colormap");
  if ( dirichlet_flag ) toggle_save("dirichlet_mode");
  if ( sobolev_flag ) toggle_save("sobolev_mode");
  if ( pop_disjoin_flag ) toggle_save("pop_disjoin");
  if ( pop_enjoin_flag ) toggle_save("pop_enjoin");
  if ( pop_to_face_flag ) toggle_save("pop_to_face");
  if ( pop_to_edge_flag ) toggle_save("pop_to_edge");
  if ( ps_colorflag > 0 ) toggle_save("ps_colorflag");
  if ( ps_colorflag == 0 ) toggle_save_off("ps_colorflag");
  if ( ps_cmykflag ) toggle_save("ps_cmykflag");
  if ( labelflag == 0 ) toggle_save_off("ps_labelflag");
  if ( labelflag > 0  ) toggle_save("ps_labelflag");
  if ( crossingflag > 0 ) toggle_save("ps_crossingflag");
  if ( crossingflag == 0 ) toggle_save_off("ps_crossingflag");
  if ( smooth_graph_flag ) toggle_save("smooth_graph");
  if ( hessian_by_diff_flag ) toggle_save("hessian_diff");
  if ( !hessian_normal_flag ) toggle_save_off("hessian_normal");
  if ( hessian_normal_perp_flag ) toggle_save("hessian_normal_perp");
  if ( hessian_normal_one_flag ) toggle_save("hessian_normal_one");
  if ( hessian_double_normal_flag ) toggle_save("hessian_double_normal");
  if ( post_project_flag ) toggle_save("post_project");
  if ( mean_curv_int_flag ) toggle_save("mean_curvature_integral");
  if ( normal_curvature_flag ) toggle_save("normal_curvature");
  if ( div_normal_curvature_flag ) toggle_save("div_normal_curvature");
  if ( !shading_flag ) toggle_save_off("shading");
  if ( !color_flag ) toggle_save_off("facet_colors");
  if ( boundary_curvature_flag ) toggle_save("boundary_curvature");
  if ( normal_motion_flag ) toggle_save("normal_motion");
  if ( check_pinning_flag ) toggle_save("pinning");
  if ( metric_convert_flag ) toggle_save("metric_conversion");
  if ( autorecalc_flag ) toggle_save("autorecalc");
  if ( make_pos_def_flag ) toggle_save("force_pos_def");
  if ( !gv_binary_flag ) toggle_save_off("gv_binary");
  if ( self_similar_flag ) toggle_save("self_similar");
  if ( interp_bdry_param ) toggle_save("interp_bdry_param");
  if ( web.bodycount && !web.gravflag ) toggle_save_off("gravity");
  if ( hessian_linear_metric_flag )
  { toggle_save("linear_metric");
     sprintf(msg,"linear_metric_mix := %s\n",exact_real(linear_metric_mix));
     outstring(msg);
  }

  if ( transform_expr[0] )
  { 
    sprintf(msg,"transform_expr \"%s\"\n",transform_expr);
    outstring(msg);
  }
  if ( !transforms_flag && (transform_count>1)) toggle_save_off("transforms");
  outstring("\n\n");
  if ( web.target_tolerance != DEFAULT_TARGET_TOLERANCE )
  { sprintf(msg,"target_tolerance := %s\n",exact_real(web.target_tolerance));
    outstring(msg);
  }
  if ( brightness != DEFAULT_BRIGHTNESS )
  { sprintf(msg,"brightness := %s\n",exact_real(brightness));
    outstring(msg);
  }

  list_procedures(LIST_FULL);

  if ( show_expr[EDGE] ) 
  { 
    outstring(print_express(show_command+EDGE,'X'));
    outstring("\n");
  }
  if ( show_expr[FACET] ) 
  { 
    outstring(print_express(show_command+FACET,'X'));
    outstring("\n");
  }

  /* windup */
  outfd = old_fd;
} /* end bottom_dump */

/*********************************************************************
*
* function: facetedge_dump()
*
* purpose:  List facetedge with facet and edge links.  Meant for
*           screen display for debugging, not standard dump file.
*
*/
void facetedge_dump(
  facetedge_id fe,
  FILE *fd
)
{ edge_id e_id;
  facet_id f_id;
  facetedge_id nf = get_next_facet(fe);
  facetedge_id pf = get_prev_facet(fe);
  facetedge_id ne = get_next_edge(fe);
  facetedge_id pe = get_prev_edge(fe);
  FILE *old_fd = outfd;
  int i; 
  struct extra *ex;
  outfd = fd;

  e_id = get_fe_edge(fe);
  f_id = get_fe_facet(fe);
  sprintf(msg,"%6s      %5s    %5s  %8s %8s     %8s %8s",
      ELNAME(fe), SELNAME1(e_id), SELNAME2(f_id),
      (valid_id(pe) ? SELNAME3(pe) : "0"), 
      (valid_id(ne) ? SELNAME4(ne) : "0"), 
      (valid_id(pf) ? SELNAME5(pf) : "0"), 
      (valid_id(nf) ? SELNAME6(nf) : "0")); 
  outstring(msg); 

  /* extra attributes */
  for ( i = 0, ex = EXTRAS(FACETEDGE) ; 
                i < web.skel[FACETEDGE].extra_count; i++,ex++ )
    { char *at = get_extra(fe,i);
      if ( !(ex->flags & DUMP_ATTR) ) continue;
      if ( ex->array_spec.datacount == 0 ) continue;
      sprintf(msg," %s ",ex->name);
      print_array_attribute(ex,at);
    }
  outstring("\n");
  outfd = old_fd;
} /* end facetedge_dump() */


/*********************************************************************
*
*  Function:  dump_force()
*
*  Purpose:    List forces at vertices for debugging purposes.
*/

void dump_force()
{
  char name[400];

  FILE *fd;
  vertex_id v_id;
  int i;
  FILE *old_fd = outfd;

  prompt("Enter name of dump file: ",name,sizeof(name));
  if ( name[0] == '\0' ) return;

  fd = fopen(name,"w");

  if ( fd == NULL )
  { sprintf(errmsg,"Cannot open file %s.\n",name);
    kb_error(1008,errmsg,RECOVERABLE);
  }

  outfd = fd;
  sprintf(msg,"%s: Dump of force.\n\n",name); outstring(msg); 

  /* vertex dump */
  outstring("\nvertices              coordinates      \n");
  FOR_ALL_VERTICES(v_id)
  { REAL *x,*f,mag;
    x = get_coord(v_id);
    switch(SDIM)
        { case 2:
#ifdef FLOAT128
          sprintf(msg,"%3s    %17.*Qf %17.*Qf  |x| = %17.*Qf ",
             ELNAME(v_id),DPREC,x[0],DPREC,x[1],DPREC,sqrt(SDIM_dot(x,x))); 
#elif defined(LONGDOUBLE)
          sprintf(msg,"%3s    %17.*Lf %17.*Lf  |x| = %17.*Lf ",
             ELNAME(v_id),DPREC,x[0],DPREC,x[1],DPREC,sqrt(SDIM_dot(x,x))); 
#else
          sprintf(msg,"%3s    %17.15f %17.15f  |x| = %17.15f ",
             ELNAME(v_id),x[0],x[1],sqrt(SDIM_dot(x,x))); 
#endif 
             outstring(msg); 
            break;
          case 3:
#ifdef FLOAT128
          sprintf(msg,"%3s  %17.*Qf %17.*Qf %17.*Qf  |x| = %17.*Qf ",
             ELNAME(v_id),DPREC,x[0],DPREC,x[1],DPREC,x[2],DPREC,sqrt(SDIM_dot(x,x))); 
#elif defined(LONGDOUBLE)
          sprintf(msg,"%3s  %17.*Lf %17.*Lf %17.*Lf  |x| = %17.*Lf ",
             ELNAME(v_id),DPREC,x[0],DPREC,x[1],DPREC,x[2],DPREC,sqrt(SDIM_dot(x,x))); 
#else
          sprintf(msg,"%3s  %17.15f %17.15f %17.15f  |x| = %17.15f ",
             ELNAME(v_id),x[0],x[1],x[2],sqrt(SDIM_dot(x,x))); 
#endif 
             outstring(msg); 
            break;
         }
    if ( get_vattr(v_id) & CONSTRAINT )
    { conmap_t *conmap = get_v_constraint_map(v_id);
      struct constraint *con;
      sprintf(msg,"  constraints "); outstring(msg); 
      for ( i = 1 ; i <= (int)conmap[0] ; i++ )
      { con = get_constraint(conmap[i]);
        if ( !(con->attr & GLOBAL) )
        { if ( con->attr & NAMED_THING )
           { sprintf(msg,"%s ",con->name); outstring(msg); }
          else
           { sprintf(msg,"%d ",conmap[i]&CONMASK); outstring(msg); }
    }
      }
    }
    if ( get_vattr(v_id)&FIXED ) { sprintf(msg, "  fixed "); outstring(msg); }
    sprintf(msg,"\n"); outstring(msg); 

    f = get_force(v_id);
    mag = sqrt(SDIM_dot(f,f));
    switch(SDIM)
    { case 2:
#ifdef FLOAT128
          sprintf(msg,"f:    %17.*Qf %17.*Qf |f| = %g\n\n",
             DPREC,f[0],DPREC,f[1],(DOUBLE)mag); outstring(msg); 
#elif defined(LONGDOUBLE)
          sprintf(msg,"f:    %17.*Lf %17.*Lf |f| = %g\n\n",
             DPREC,f[0],DPREC,f[1],(DOUBLE)mag); outstring(msg); 
#else
          sprintf(msg,"f:    %17.15f %17.15f |f| = %g\n\n",
             f[0],f[1],(DOUBLE)mag); outstring(msg); 
#endif 
          break;
      case 3:
#ifdef FLOAT128
          sprintf(msg,"f:    %17.*Qf %17.*Qf %17.*Qf  |f| = %g\n\n",
             DPREC,f[0],DPREC,f[1],DPREC,f[2],(DOUBLE)mag); outstring(msg); 
#elif defined(LONGDOUBLE)
          sprintf(msg,"f:    %17.*Lf %17.*Lf %17.*Lf  |f| = %g\n\n",
             DPREC,f[0],DPREC,f[1],DPREC,f[2],(DOUBLE)mag); outstring(msg); 
#else
          sprintf(msg,"f:    %17.15f %17.15f %17.15f  |f| = %g\n\n",
             f[0],f[1],f[2],(DOUBLE)mag); outstring(msg); 
#endif 
      break;
    }
  }

  fclose(fd);

  outfd = old_fd;
} /* end dump_force */

/***********************************************************************************
*
* function: list_attributes()
*
* purpose: List all defined attributes of elements (the ones with entries
*     in attribute table, not flags like FIXED).
*
*/

void list_attributes()
{ int n,k,j;
  struct extra *ex;

  outstring(
     "Extra attributes (and dynamically allocated internal attributes)\n");
  for ( n = 0 ; n < NUMELEMENTS ; n++ )
  {  
      sprintf(msg,"%s attributes:\n",typenames[n]); outstring(msg);
      for ( k = 0 ; k < web.skel[n].extra_count ; k++ )
      { ex = EXTRAS(n)+k;       
        sprintf(msg,"%32s %s",ex->name,datatype_name[ex->type]);
        for ( j = 0 ; j < ex->array_spec.dim ; j++ )
          sprintf(msg+strlen(msg),"[%d]",ex->array_spec.sizes[j]);
        strcat(msg,"\n");
        outstring(msg);       
      }
  }
} /* end list_attributes() */

/**************************************************************************
*
* Function: list_quantity()
* 
* Purpose: List quantity in top of datafile, and for "list quantity" 
*          command.
*/
void list_quantity(int k  /* quantity number */)
{ struct gen_quant *q;
  int i;
  struct method_instance *mi;

  q = GEN_QUANT(k);
 
  /* first, its methods */
  outstring("\n");
  for ( i = 0 ; i < q->method_count ; i++ )
  { mi = METH_INSTANCE(q->meth_inst[i]); 
    if ( mi->flags & (IMPLICIT_INSTANCE|DEFAULT_INSTANCE|PRINTED_INST) ) 
      continue;
    outstring("METHOD_INSTANCE "); 
    outstring(mi->name);
    outstring(" METHOD ");
    outstring(basic_gen_methods[mi->gen_method].name);
    dump_method_specs(q->meth_inst[i]);
    mi->flags |= PRINTED_INST; // to prevent printing for multiple quants
  }
  switch ( q->flags & (Q_INFO|Q_FIXED|Q_ENERGY|Q_CONSERVED) )
  { case Q_INFO:
      sprintf(msg,"QUANTITY %s INFO_ONLY ",q->name); outstring(msg); 
      if ( q->pressure != 0.0 )
      { sprintf(msg," lagrange_multiplier %s ",exact_real(q->pressure)); outstring(msg); }
      break;
    case Q_CONSERVED:
        sprintf(msg,"QUANTITY %s CONSERVED  lagrange_multiplier %s",
                  q->name,exact_real(q->pressure));
        outstring(msg); 
        break;
    case Q_FIXED:
        sprintf(msg,"QUANTITY %s FIXED = %s  lagrange_multiplier %s",
                  q->name,exact_real(q->target),exact_real(q->pressure));
        outstring(msg); 
        break;
    case Q_ENERGY:
        sprintf(msg,"QUANTITY %s ENERGY ",q->name); outstring(msg); 
        if ( q->pressure != 0.0 )
        { sprintf(msg," lagrange_multiplier %s ",exact_real(q->pressure)); outstring(msg); }
        break;
   }
   if ( q->tolerance >= 0.0 ) 
   { sprintf(msg," tolerance %s ",exact_real(q->tolerance)); outstring(msg); }
   if ( q->modulus != 1.0 ) 
   { sprintf(msg," modulus %s ",exact_real(q->modulus)); outstring(msg); }
   if ( q->volconst != 0.0 ) 
   { sprintf(msg," volconst %s ",exact_real(q->volconst)); outstring(msg); }
   if ( q->flags & Q_COMPOUND )
   { outstring(" function ");
     outstring(print_express(&q->expr,'\0'));
   }
   else for ( i = 0 ; i < q->method_count ; i++ )
   { mi = METH_INSTANCE(q->meth_inst[i]); 
     outstring(" method ");
     if ( mi->flags & (IMPLICIT_INSTANCE|DEFAULT_INSTANCE) )
     { outstring(basic_gen_methods[mi->gen_method].name);
       dump_method_specs(q->meth_inst[i]);
     }
     else outstring(mi->name);
   }
   outstring("\n"); 

} // end list_quantity()

/**************************************************************************
*
* Function: list_method_instance()
* 
* Purpose: List method instance in top of datafile, and implement 
*          "list method_instance" command.
*/
void list_method_instance(int k /* method number */ )
{ struct method_instance *mi = METH_INSTANCE(k);
 
  outstring("METHOD_INSTANCE "); 
  outstring(mi->name);
  outstring(" METHOD ");
  outstring(basic_gen_methods[mi->gen_method].name);
  dump_method_specs(k);

} // end list_method_instance()

/**************************************************************************
*
* Function: list_constraint()
* 
* Purpose: List constraint in top of datafile, and implement 
*          "list constraint" command.
*/
void list_constraint(int cnum /* constraint number */ )
{ struct constraint *con = get_constraint(cnum);
  int j;
  
  if ( con->attr & NAMED_THING )
     sprintf(msg,"\nCONSTRAINT %s  ",con->name);
  else sprintf(msg,"\nCONSTRAINT %d  ",cnum); 
  outstring(msg); 
  if ( con->attr & NONWALL     )  outstring("   NONWALL "); 
  if ( con->attr & B_CONVEX    )  outstring("   CONVEX "); 
  if ( con->attr & NONNEGATIVE )  outstring("  NONNEGATIVE"); 
  if ( con->attr & NONPOSITIVE )  outstring("  NONPOSITIVE"); 
  if ( con->attr & GLOBAL      )  outstring("  GLOBAL"); 
  if ( con->content_rank ) 
  { sprintf(msg," content_rank %d\n",con->content_rank);
    outstring(msg);
  }

  outstring("\nFUNCTION:  ");
  outstring(print_express(con->formula,'X'));
  outstring("\n"); 

  if ( (con->attr & CON_ENERGY)  )
  { outstring("ENERGY \n");
    for ( j = 0 ; j < con->compcount ; j++ )
    { sprintf(msg,"E%1d: ",j+1); outstring(msg); 
      outstring(print_express(con->envect[j],'X'));
      outstring("\n"); 
    }
  }
  if ( con->attr & CON_CONTENT )
  { outstring("CONTENT \n");
    for ( j = 0 ; j < con->compcount ; j++ )
    { sprintf(msg,"C%1d: ",j+1); outstring(msg); 
      outstring(print_express(con->convect[j],'X'));
      outstring("\n"); 
    }
  }
} // end list_constraint()

/**************************************************************************
*
* Function: list_boundary()
* 
* Purpose: List boundary in top of datafile, and implement 
*          "list boundary" command.
*/
void list_boundary(int bnum /* boundary number */)
{ struct boundary * bdry = web.boundaries + bnum;
  int j;

  if ( bdry->attr & NAMED_THING )
     sprintf(msg,"\nBOUNDARY %s  PARAMETERS %d",bdry->name,bdry->pcount); 
  else sprintf(msg,"\nBOUNDARY %d  PARAMETERS %d",bnum,bdry->pcount); 
  outstring(msg); 
  if ( bdry->attr & B_CONVEX ) outstring(" CONVEX");
  if ( bdry->attr & NONWALL  ) outstring(" NONWALL ");
  if ( bdry->attr & PARTNER_HITTING ) outstring(" PARTNER_HITTING ");
  if ( bdry->content_rank ) 
  { sprintf(msg," content_rank %d\n",bdry->content_rank);
    outstring(msg);
  }
  outstring("\n"); 
  for ( j = 0 ; j < SDIM ; j++ )
  { sprintf(msg,"X%1d: ",j+1); outstring(msg); 
    outstring(print_express(bdry->coordf[j],'P'));
    outstring("\n");
  }

  if ( (bdry->attr & CON_ENERGY)  )
  { outstring("ENERGY \n");
    for ( j = 0 ; j < bdry->compcount ; j++ )
    { sprintf(msg,"E%1d: ",j+1); outstring(msg); 
      outstring(print_express(bdry->envect[j],'X'));
      outstring("\n"); 
    }
  }
  if ( bdry->attr & CON_CONTENT )
  { outstring("CONTENT \n");
    for ( j = 0 ; j < bdry->compcount ; j++ )
    { sprintf(msg,"C%1d: ",j+1); outstring(msg); 
      outstring(print_express(bdry->convect[j],'X'));
      outstring("\n"); 
    }
  }

  outstring("\n");
} /* end list_boundaryconstraint() */

/*************************************************************************
*
* Function: list_forwards()
*
* Purpose: list forward declared names
*/
void list_forwards()
{ int i;
  int title_flag = 0;


  /* constraints */
  for ( i = 0 ; i < web.maxcon ; i++ )
  { struct constraint *con = get_constraint(i);
    if ( !(con->attr & IN_USE) ) 
      continue;
    if ( isdigit(con->name[0]) )
      continue;
    if ( !title_flag )  outstring("\n// Forward declarations\n");
    title_flag = 1;
    outstring("constraint ");
    outstring(con->name);
    outstring(";\n");
  }

  /* boundaries */
  for ( i = 0 ; i < web.bdrymax ; i++ )
  { struct boundary *bdry = web.boundaries + i;
    if ( !(bdry->attr & IN_USE) ) 
      continue;
    if ( isdigit(bdry->name[0]) )
      continue;
    if ( !title_flag )  outstring("\n// Forward declarations\n");
    title_flag = 1;
    outstring("boundary ");
    outstring(bdry->name);
    outstring(";\n");
  }  
 
  /* quantities */
  for ( i = 0 ; i < gen_quant_count ; i++ )
  { struct gen_quant *q = GEN_QUANT(i);
    if ( q->flags & (Q_DELETED|DEFAULT_QUANTITY) )
       continue;
    if ( !title_flag )  outstring("\n// Forward declarations\n");
    title_flag = 1;
    outstring("quantity ");
    outstring(q->name);
    outstring(";\n");
  }
 
  /* method_instances */
  for ( i = LOW_INST ; i < meth_inst_count ; i++ )
  { struct method_instance *mi = METH_INSTANCE(i);
    if ( mi->flags & (Q_DELETED|IMPLICIT_INSTANCE|DEFAULT_INSTANCE) )
      continue;
    if ( !title_flag )  outstring("\n// Forward declarations\n");
    title_flag = 1;
    outstring("method_instance ");
    outstring(mi->name);
    outstring(";\n");
  }

  if ( title_flag )
     outstring("// End forward declarations\n\n");

} /* end list_forwards() */
