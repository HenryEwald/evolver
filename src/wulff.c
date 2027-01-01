/*************************************************************
*  This file is part of the Surface Evolver source code.     *
*  Programmer:  Ken Brakke, brakke@susqu.edu                 *
*************************************************************/

/****************************************************************
*
*  File: wulff.c
*
*  Purpose:  Routines dealing with surface energy as function
*             of normal direction.
*/

/*****************************************************************
*
*  Discussion:  For a chunk of surface represented by its
*  normal vector N (length is area of chunk), its energy is
*  the inner product of N with the Wulff vector W, which is a
*  function of N.  For a given set of Wulff vectors, W is the
*  one whose inner product with N is greatest.  The Wulff vectors
*  are the vertices of the Wulff crystal.  For simple area,
*  W is the normalization of N.
*
*  Force is energy gradient, so for N depending on a parameter u,
*
*        dE/du = <dN/du,W> + <N,dW/du>
*
*  However, the fact that W has maximal product with N implies
*  <N,dW/du> = 0, so  dE/du = <dN/du,W>.  So we need only
*  the Wulff vector to calculate both energy and force.
*/

#include "include.h"

/*******************************************************
*
*  wulff_line()
*
*  Purpose: Read one line of a Wulff vector file.  Text from
*           two slashes on is a comment.
*
*  Return:  Number of components put in row, 0 for a blank line,
*           -1 for a line with a comment only, -2 if something
*           else than SDIM numbers is on the line.
*/

static int wulff_line(char *line, REAL *row)
{
  char *c,*end;
  int j;

  for ( c = line ; isspace((unsigned char)*c) ; c++ ) ;
  if ( *c == 0 ) return 0;
  if ( (c[0] == '/') && (c[1] == '/') ) return -1;

  for ( j = 0 ; ; j++ )
  { REAL x;
#if defined(LONGDOUBLE) && !defined(FLOAT128)
    x = strtold(c,&end);
#else
    x = strtod(c,&end);
#endif
    if ( (end == c) || (j >= SDIM) || !is_finite(x) ) return -2;
    row[j] = x;
    c = end;
    if ( *c && !isspace((unsigned char)*c) && ((c[0] != '/') || (c[1] != '/')) )
      return -2;
    while ( isspace((unsigned char)*c) ) c++;
    if ( (*c == 0) || ((c[0] == '/') && (c[1] == '/')) ) break;
  }
  return (j+1 == SDIM) ? SDIM : -2;
} // end wulff_line()

/*******************************************************
*
*  wulff_initialize()
*
*  Purpose: Read in Wulff vectors from file and initialze
*           Wulff variables.  If special name, redirects
*           Wulff functions to  special functions in this 
*           file.  The file has one vector on a line, and the
*           first blank line ends it.
*
*  Input:    Name of file with Wulff vectors.
*
*  Output:  Array of Wulff vectors, wulff_flag set.  After an
*           error in the file wulff_count is 0.
*/

void wulff_initialize(char *wulffname)
{
  FILE *wfd;
  char line[1000];
  REAL row[MAXCOORD]; /* current Wulff vector */
  int k = 0;       /* number of vectors */
  int line_count = 0;
  char *problem = NULL;

  if ( (web.representation != SOAPFILM ) || (SDIM != 3) )
     kb_error(1385,"Can only do Wulff energy for 2D surface in 3D.\n",RECOVERABLE);

  if ( !wulffname || (wulffname[0] == 0) )
     kb_error(2857,"Missing Wulff file name.\n",RECOVERABLE);
  web.wulff_flag = 1;
  web.wulff_count = 0;

  /* save  name */
  strncpy(web.wulff_name,wulffname,sizeof(web.wulff_name)-1);
  web.wulff_name[sizeof(web.wulff_name)-1] = 0;

  /* test special names; longer names that start with one are files */
  if ( (strcmp(wulffname,"hemisphere") == 0) || (strcmp(wulffname,"hemi") == 0) )
  { get_wulff = hemi_wulff;
    return;
  }
  else if ( strcmp(wulffname,"lens") == 0 )
  { get_wulff = lens_wulff;
    return;
  }

  /* default is from file */
  get_wulff = file_wulff;

  wfd = path_open(wulffname,NOTDATAFILENAME);
  if ( wfd == NULL )
     { sprintf(errmsg,"Cannot open Wulff vector file %s.\n",wulffname);
       kb_error(1386,errmsg,DATAFILE_ERROR);
       return;
     }

  while ( !problem && fgets(line,sizeof(line),wfd) )
  { int found;

    line_count++;
    if ( (strlen(line) == sizeof(line)-1) && (line[sizeof(line)-2] != '\n') )
    { problem = "line too long";
      break;
    }
    found = wulff_line(line,row);
    if ( found == 0 ) break;
    if ( found == -1 ) continue;
    if ( found < 0 )
      problem = "needs the three components of one vector, separated by spaces";
    else if ( k >= MAXWULFF )
      problem = "too many vectors";
    else
      memcpy((char*)wulff_vector[k++],(char*)row,SDIM*sizeof(REAL));
  }
  fclose(wfd);

  if ( !problem && (k == 0) )
    problem = "no vector before the first blank line or the end";
  if ( problem )
  { sprintf(errmsg,"Wulff vector file %s, line %d: %s.\n",wulffname,line_count,problem);
    if ( k >= MAXWULFF )
      sprintf(errmsg+strlen(errmsg),"The limit is %d vectors.\n",MAXWULFF);
    kb_error(5910,errmsg,DATAFILE_ERROR);
    return;
  }
  web.wulff_count = k;
} // end wulff_initialize()

/******************************************************************8
*
*  Function: file_wulff()
*
*  Purpose:  Finds Wulff vector that has maximum dot product
*                with given vector.
*
*  Input:     Pointer to given vector, 
*                pointer to destination of Wulff vector.
*
*  Output:    Components of Wulff vector put in place.
*/

void file_wulff(
  REAL *norm,
  REAL *wulff
)
{
  REAL maxw = -1e20;
  REAL *w; /* Wulff vector being tested */
  int k;
  int best = 0;

  for ( k = 0 ; k < web.wulff_count ; k++ )
     { w = wulff_vector[k];
        if ( SDIM_dot(w,norm) > maxw )
          { best = k;
             maxw = SDIM_dot(w,norm);
          }
     }
  memcpy((char *)wulff,(char *)wulff_vector[best],SDIM*sizeof(REAL));
} // end file_wulff()

/******************************************************************
*
*  Function: hemi_wulff()
*
*  Purpose:  Provide Wulff vector for upper hemisphere Wulff shape.
*/

void hemi_wulff(
  REAL *normal,
  REAL *wulff
)
{
  int i;
  REAL norm;

  wulff[0] = normal[0];
  wulff[1] = normal[1];
  if ( normal[2] < 0.0 )
     wulff[2] = 0.0;
  else wulff[2] = normal[2];
  norm = sqrt(SDIM_dot(wulff,wulff));
  if ( norm > 0.0 )
     for ( i = 0 ; i < SDIM ; i++ )
        wulff[i] /= norm;
} // end hemi_wulff()

/********************************************************************
*
*  Function: lens_wulff
*
*  Purpose:  Provide Wulff vector for lens-shaped Wulff shape: two caps
*            of thickness 1/2 of unit spheres, glued together at z = 0.
*            The spheres have their centers at z = -1/2 (upper cap) and
*            z = 1/2 (lower cap), and the rim has the radius sqrt(3)/2.
*            A zero normal has no direction; it gets the center of the
*            lens, and so energy and force 0.
*/

void lens_wulff(
  REAL *normal,
  REAL *wulff
)
{
  REAL n[3];   /* normal with largest component 1, against underflow */
  REAL scale = 0.0;
  REAL norm;
  int i;

  for ( i = 0 ; i < 3 ; i++ )
    if ( fabs(normal[i]) > scale ) scale = fabs(normal[i]);
  if ( scale == 0.0 )
  { wulff[0] = wulff[1] = wulff[2] = 0.0;
    return;
  }
  for ( i = 0 ; i < 3 ; i++ ) n[i] = normal[i]/scale;

  /* test whether interior or edge Wulff vector */  
  norm = dot(n,n,2);     /* x and y only */
  if ( norm < 3*n[2]*n[2] )
     { /* interior */
        norm = sqrt(norm + n[2]*n[2]);
        wulff[0] = n[0]/norm;
        wulff[1] = n[1]/norm;
        wulff[2] = n[2]/norm - (n[2] > 0.0 ? 0.5 : -0.5);
     }
  else
     { /* edge */
        norm = sqrt(norm/0.75);
        wulff[0] = n[0]/norm;
        wulff[1] = n[1]/norm;
        wulff[2] = 0.0;
     }
} // end lens_wulff()

/************************************************************************

                 Wulff energy as method

**************************************************************************/

/************************************************************************
* function:  wulff_model_check()
* purpose: Refuse a crystalline integrand where the facets would silently
*          get their ordinary area as energy: in the quadratic and Lagrange
*          models, and in string and simplex models. Called before a change
*          of the model and after loading a datafile. The named method also
*          sets wulff_flag.
* input:   new type of the model: LINEAR, QUADRATIC or LAGRANGE
*/
void wulff_model_check(int modeltype)
{
  if ( !web.wulff_flag ) return;
  if ( (web.representation != SOAPFILM) || (SDIM != 3) )
     kb_error(1385,"Can only do Wulff energy for 2D surface in 3D.\n",RECOVERABLE);
  if ( modeltype != LINEAR )
    kb_error(2859,"Wulff energy can only be done in LINEAR model.\n",
     RECOVERABLE);
} // end wulff_model_check()

/************************************************************************
* function:  wulff_method_init()
* purpose: initialization for wulff_energy method
*/
void wulff_method_init(
  int mode,
  struct method_instance *mi
)
{ char response[PATHSIZE];

  if ( web.modeltype != LINEAR )
    kb_error(2859,"Wulff energy can only be done in LINEAR model.\n",
     RECOVERABLE);

  if ( web.wulff_flag == 0 ) 
  { prompt_user("Enter Wulff name (hemi,lens, or filename): ",response,sizeof(response));
     wulff_initialize(response);
     if ( (get_wulff == file_wulff) && (web.wulff_count == 0) )
     { web.wulff_flag = 0;
       kb_error(2857,"No Wulff vectors for method wulff_energy.\n",RECOVERABLE);
     }
  }
} // end wulff_method_init()

/************************************************************************
* function:  wulff_method_value()
* purpose: value for wulff_energy method
*/
REAL facet_wulff_value(struct qinfo *f_info)
{ REAL normal[MAXCOORD];
  REAL wulff [MAXCOORD];
  REAL density = get_facet_density(f_info->id);
  REAL energy;
  REAL side  [MAXCOORD][MAXCOORD];
  int i,j;

  for ( i = 0 ; i < FACET_EDGES ; i++ )
     { int ii = (i+1)%FACET_EDGES;
        for ( j = 0 ; j < SDIM ; j++ )
            side[i][j] = f_info->x[ii][j] - f_info->x[i][j];
     }
  /* calculate normal */ 
  cross_prod(side[0],side[1],normal);
  (*get_wulff)(normal,wulff);
  energy = SDIM_dot(wulff,normal)/2;
  return density*energy;
} // end  facet_wulff_value()

/************************************************************************
* function:  wulff_method_grad()
* purpose: gradient for wulff_energy method
*/
REAL facet_wulff_grad(struct qinfo *f_info)
{ REAL normal[MAXCOORD];
  REAL wulff [MAXCOORD];
  REAL temp  [MAXCOORD];
  REAL side  [MAXCOORD][MAXCOORD];
  REAL density = get_facet_density(f_info->id);
  REAL energy;
  int i,j;

  for ( i = 0 ; i < FACET_EDGES ; i++ )
     { int ii = (i+1)%FACET_EDGES;
        for ( j = 0 ; j < SDIM ; j++ )
            side[i][j] = f_info->x[ii][j] - f_info->x[i][j];
     }
  /* calculate normal */ 
  cross_prod(side[0],side[1],normal);
  (*get_wulff)(normal,wulff);
  /* force on each vertex */
  for ( i = 0 ; i < FACET_VERTS ; i++ )  /* vertex loop */
      { int k;
         j = (i+1)%FACET_EDGES;  /* opposite side */
         cross_prod(side[j],wulff,temp);
         for ( k = 0 ; k < SDIM ; k++ ) 
             f_info->grad[i][k] -= density*temp[k]/2;
      }
  energy = SDIM_dot(wulff,normal)/2;
  return density*energy;
} // end facet_wulff_grad()

