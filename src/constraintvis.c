/* Constraint formula evaluation belongs to the real engine. No model
   elements are created, projected, moved or assigned by this sampler. */
#include "include.h"
#include "constraintvis.h"
#ifdef EVOLVER_BRIDGE
struct convis_snapshot convis;
static REAL *sample_grid;
static unsigned long long sampled_hash;
static int sampled;
static REAL *patches;
static int patch_rows;
/* D-299: the one-sided constraints that clip every other surface. */
static int guards[CONVIS_MAX_SURFACES],guard_count;
/* The automatic box, and which of its sides were cut at the mesh. */
static int trimmed[3][2];
static double cell_size;
/* A formula error at a sample point only means "no surface here". */
static jmp_buf trap_jump;
static int trapping;

int convis_trap(int mode)
{
  if(!trapping || mode==UNRECOVERABLE)return 0;
  if(mode==WARNING)return 1;
  trapping=0;longjmp(trap_jump,1);
  return 1;
}
static double convis_undefined(void)
{ volatile double zero=0;return zero/zero; }
static double convis_eval(int number,const double p[3])
{
  struct thread_data *td=GET_THREAD_DATA;
  /* The stack may be reallocated inside eval(), so keep offsets. */
  volatile int top=(int)(td->stack_top-td->eval_stack);
  volatile int frame=td->frame_spot,flag=iterate_flag,trace=eval_stack_trace_spot;
  volatile double value;
  REAL coord[MAXCOORD];
  int k;
  memset(coord,0,sizeof(coord));for(k=0;k<3;k++)coord[k]=(REAL)p[k];
  if(setjmp(trap_jump)==0) {
    trapping=1;
    value=(double)eval(get_constraint(number)->formula,coord,NULLID,NULL);
    trapping=0;
  } else {
    td=GET_THREAD_DATA;
    td->stack_top=td->eval_stack+top;td->frame_spot=frame;
    iterate_flag=flag;eval_stack_trace_spot=trace;
    value=convis_undefined();
  }
  return value;
}
/* Samples have no element, so a formula that reads one cannot be drawn.
   The default preview also leaves out calls, which may have side effects. */
static int convis_formula_ok(int number,int automatic)
{
  struct expnode *formula=get_constraint(number)->formula;
  struct treenode *node;
  if(!formula || !formula->start || formula->start[1].type!=SETUP_FRAME_NODE)return 0;
  for(node=formula->start+2;node->type!=FINISHED_NODE;node++)switch(node->type) {
    case PUSHCONST_NODE: case PUSHPI_NODE: case PUSHE_NODE: case PUSHG_NODE:
    case PUSHGLOBAL_NODE: case PUSH_PERM_GLOBAL_NODE: case PUSHPARAM_NODE:
    case PLUS_NODE: case MINUS_NODE: case EQUATE_NODE: case TIMES_NODE:
    case DIVIDE_NODE: case REALMOD_NODE: case IMOD_NODE: case IDIV_NODE:
    case CHS_NODE: case INV_NODE: case SQR_NODE: case INTPOW_NODE: case POW_NODE:
    case GT_NODE: case GE_NODE: case LT_NODE: case LE_NODE: case EQ_NODE: case NE_NODE:
    case NOT_NODE: case AND_NODE: case OR_NODE: case CONJUNCTION_END_NODE:
    case COND_TEST_NODE: case COND_EXPR_NODE: case COND_ELSE_NODE:
    case MAXIMUM_NODE: case MINIMUM_NODE: case ABS_NODE: case FLOOR_NODE: case CEIL_NODE:
    case SQRT_NODE: case EXP_NODE: case LOG_NODE: case SIN_NODE: case COS_NODE: case TAN_NODE:
    case ASIN_NODE: case ACOS_NODE: case ATAN_NODE: case ATAN2_NODE:
    case SINH_NODE: case COSH_NODE: case TANH_NODE:
    case ASINH_NODE: case ACOSH_NODE: case ATANH_NODE:
    case ELLIPTICK_NODE: case ELLIPTICE_NODE:
    case INCOMPLETE_ELLIPTICF_NODE: case INCOMPLETE_ELLIPTICE_NODE:
      break;
    case ARRAY_HEAD_NODE: case ARRAYEVAL_NODE: case USERFUNC_NODE:
    case PROCEDURE_CALL_NODE: case FUNCTION_CALL_NODE: case FUNCTION_CALL_RETURN_NODE:
      if(automatic)return 0;
      break;
    default: return 0;
  }
  return 1;
}
int convis_drawable(int number)
{ return convis_formula_ok(number,0); }

static struct array *convis_array(char *name,int type,int count)
{
  int id=lookup_global(name);
  struct global *g;
  if(id<0) return NULL;
  g=globals(id);
  if(!(g->flags&ARRAY_PARAM) || !g->attr.arrayptr) return NULL;
  if(g->attr.arrayptr->datatype!=type || g->attr.arrayptr->datacount!=count)
    return NULL;
  return g->attr.arrayptr;
}
/* D-222: gui_constraint_patches may have any row count up to
   CONVIS_MAX_PATCHES; convis_prepare checks its shape. */
static struct array *convis_patch_array(void)
{
  int id=lookup_global("gui_constraint_patches");
  struct global *g;
  if(id<0) return NULL;
  g=globals(id);
  if(!(g->flags&ARRAY_PARAM) || !g->attr.arrayptr || g->attr.arrayptr->datatype!=REAL_TYPE) return NULL;
  return g->attr.arrayptr;
}
int convis_config(int *selected,int *clip,int *resolution)
{
  struct array *config=convis_array("gui_constraint_view",REAL_TYPE,10);
  struct array *numbers=convis_array("gui_constraint_numbers",INTEGER_TYPE,CONVIS_MAX_SURFACES);
  REAL *settings;
  if(!config || !numbers)return 0;
  settings=(REAL *)((char *)config+config->datastart);
  if(!(settings[1]>=16 && settings[1]<=64 && settings[8]>=-1 && settings[8]<=web.maxcon))return 0;
  memcpy(selected,(char *)numbers+numbers->datastart,CONVIS_MAX_SURFACES*sizeof(int));
  *clip=(int)settings[8];*resolution=(int)settings[1];return 1;
}
int convis_supported(void)
{
  int i,j,k;
  if(SDIM!=3 || web.torus_flag || web.symmetry_flag || slice_view_flag) return 0;
  if(transforms_flag && !view_transforms && transform_count>1)return 0;
  if(transforms_flag && view_transforms) for(k=0;k<transform_count;k++)
    for(i=0;i<HOMDIM;i++) for(j=0;j<HOMDIM;j++)
      if(view_transforms[k][i][j]!=(REAL)(i==j)) return 0;
  return 1;
}
const char *convis_reason(void)
{
  return "Constraint previews need a 3D model without periodic/symmetry copies, nonidentity view transforms or slicing.";
}
void convis_reset(void)
{
  free(sample_grid);sample_grid=NULL;
  free(convis.triangles);memset(&convis,0,sizeof(convis));sampled=0;
  patches=NULL;patch_rows=0;guard_count=0;trapping=0;
}
void convis_error_cleanup(void)
{ if(sample_grid || !convis.complete)convis_reset(); }
static unsigned long long convis_hash_bytes(unsigned long long hash,
                                           const void *data,size_t count)
{
  const unsigned char *p=(const unsigned char *)data;
  while(count--) { hash^=*p++;hash*=1099511628211ULL; }
  return hash;
}
static int convis_finite(double v)
{ return v==v && (v==0 || v+v!=v); }
static int convis_has_junctions(struct expnode *formula)
{
  struct treenode *node;
  if(!formula || !formula->start || !formula->root)return 0;
  for(node=formula->start;node<=formula->root;node++)
    if(node->type==ABS_NODE || node->type==MINIMUM_NODE || node->type==MAXIMUM_NODE)return 1;
  return 0;
}
static void convis_emit(double p[3][3],int number)
{
  double a[3],b[3],normal[3],length;
  struct convis_triangle *t;
  int i,k;
  for(k=0;k<3;k++) {a[k]=p[1][k]-p[0][k];b[k]=p[2][k]-p[0][k];}
  normal[0]=a[1]*b[2]-a[2]*b[1];normal[1]=a[2]*b[0]-a[0]*b[2];normal[2]=a[0]*b[1]-a[1]*b[0];
  length=sqrt(normal[0]*normal[0]+normal[1]*normal[1]+normal[2]*normal[2]);
  if(!(length>0) || !convis_finite(length)) return;
  if(convis.count>=CONVIS_MAX_TRIANGLES) {convis.truncated=1;return;}
  t=&convis.triangles[convis.count++];t->number=number;
  for(k=0;k<3;k++) {t->normal[k]=normal[k]/length;for(i=0;i<3;i++)t->point[i][k]=p[i][k];}
}
/* Largest slope along an axis. One-sided differences keep it nonzero at the
   kink of abs, min or max, where a central difference cancels. */
static double convis_slope(int number,const double p[3],double value)
{
  double h=cell_size*0.001,slope=0;int k,side;
  for(k=0;k<3;k++)for(side=-1;side<=1;side+=2) {
    double q[3],d;
    memcpy(q,p,sizeof(q));q[k]+=side*h;d=fabs(convis_eval(number,q)-value)/h;
    if(convis_finite(d) && d>slope)slope=d;
  }
  return slope;
}
/* Value of a one-sided constraint, positive inside. A point that lies on its
   surface to within rounding counts as inside: another constraint can follow
   the same wall, and the sign there is noise. */
static double convis_guard_value(int number,const double p[3])
{
  double value=convis_eval(number,p),inside;
  if(!convis_finite(value))return value;
  inside=get_constraint(number)->attr&NONPOSITIVE?-value:value;
  if(inside<0 && -inside<=1e-7*cell_size*convis_slope(number,p,value))return 0;
  return inside;
}
static void convis_guard_emit(double p[3][3],int number,int guard)
{
  double polygon[6][3],triangle[3][3],value[3];
  int i,j,k,it,count=0;
  while(guard<guard_count && guards[guard]==number)guard++;
  if(guard>=guard_count) {convis_emit(p,number);return;}
  for(i=0;i<3;i++) {
    value[i]=convis_guard_value(guards[guard],p[i]);
    if(!convis_finite(value[i])) {convis.dropped++;return;}
  }
  for(i=0;i<3;i++) {
    j=(i+1)%3;
    if(value[i]>=0) {for(k=0;k<3;k++)polygon[count][k]=p[i][k];count++;}
    if((value[i]<0)!=(value[j]<0)) {
      /* Bisect from the inside corner whichever way the edge runs, so that
         neighbouring triangles get the same point. */
      int in=value[i]<0?j:i,out=value[i]<0?i:j;
      double low=0,high=1,q[3];
      double sign=get_constraint(guards[guard])->attr&NONPOSITIVE?-1:1;
      double slack=1e-7*cell_size*convis_slope(guards[guard],p[out],sign*value[out]);
      if(value[in]>0)for(it=0;it<24;it++) {
        double t=(low+high)/2,f;
        for(k=0;k<3;k++)q[k]=p[in][k]+t*(p[out][k]-p[in][k]);
        f=sign*convis_eval(guards[guard],q);
        if(f>=-slack)low=t;else high=t;
      }
      for(k=0;k<3;k++)polygon[count][k]=p[in][k]+low*(p[out][k]-p[in][k]);
      count++;
    }
  }
  for(i=1;i+1<count;i++) {
    for(k=0;k<3;k++){triangle[0][k]=polygon[0][k];triangle[1][k]=polygon[i][k];triangle[2][k]=polygon[i+1][k];}
    convis_guard_emit(triangle,number,guard+1);
  }
}
static void convis_clip_emit(double p[3][3],int number)
{
  int row,matched=0;
  /* Explicit datafile patches describe finite walls, not solver constraint
     memberships (which can describe the complementary fluid openings). */
  if(patches)for(row=0;row<patch_rows;row++) {
    REAL *box=patches+7*row;
    double polygon[32][3],next[32][3],triangle[3][3];
    int count=3,axis,end,i,j,k,out;
    if(box[0]!=(REAL)(number+1))continue;
    matched=1;
    for(i=0;i<3;i++)for(k=0;k<3;k++)polygon[i][k]=p[i][k];
    for(axis=0;axis<3 && count;axis++)for(end=0;end<2 && count;end++) {
      double bound=(double)box[1+2*axis+end];out=0;
      for(i=0;i<count;i++) {
        double a,b;j=(i+1)%count;
        a=end?bound-polygon[i][axis]:polygon[i][axis]-bound;
        b=end?bound-polygon[j][axis]:polygon[j][axis]-bound;
        if(a>=0){for(k=0;k<3;k++)next[out][k]=polygon[i][k];out++;}
        if((a<0)!=(b<0)) {
          double t=a/(a-b);
          for(k=0;k<3;k++)next[out][k]=polygon[i][k]+t*(polygon[j][k]-polygon[i][k]);
          out++;
        }
      }
      count=out;memcpy(polygon,next,count*sizeof(polygon[0]));
    }
    for(i=1;i+1<count;i++) {
      for(k=0;k<3;k++){triangle[0][k]=polygon[0][k];triangle[1][k]=polygon[i][k];triangle[2][k]=polygon[i+1][k];}
      convis_guard_emit(triangle,number,0);
    }
  }
  if(!matched)convis_guard_emit(p,number,0);
}
static void convis_interpolate(double out[3],double a[3],double b[3],double fa,double fb,int number)
{
  /* A linear value interpolation across abs/min/max fields invents large
     shoulders on thin plates. Bracket the actual engine zero instead. */
  double low=0,high=1,flow=fa,fhigh=fb,t=fa/(fa-fb),last,f;int k,it,side=0;
  double coord[3];
  /* False position with the Illinois step, which needs a few evaluations on
     a smooth formula; plain bisection finishes a stubborn one. */
  for(it=0;it<32;it++) {
    for(k=0;k<3;k++)coord[k]=a[k]+t*(b[k]-a[k]);
    f=convis_eval(number,coord);
    if(!convis_finite(f) || f==0)break;
    if((f<0)==(fa<0)) {low=t;flow=f;if(side==1)fhigh/=2;side=1;}
    else {high=t;fhigh=f;if(side==-1)flow/=2;side=-1;}
    last=t;
    t=it<8?low+(high-low)*flow/(flow-fhigh):(low+high)/2;
    if(fabs(t-last)<1e-10)break;
  }
  for(k=0;k<3;k++)out[k]=a[k]+t*(b[k]-a[k]);
}
static void convis_orient_emit(double triangle[3][3],double direction[3],int number)
{
  double a[3],b[3],normal[3],dot=0;int k;
  for(k=0;k<3;k++){a[k]=triangle[1][k]-triangle[0][k];b[k]=triangle[2][k]-triangle[0][k];}
  normal[0]=a[1]*b[2]-a[2]*b[1];normal[1]=a[2]*b[0]-a[0]*b[2];normal[2]=a[0]*b[1]-a[1]*b[0];
  for(k=0;k<3;k++)dot+=normal[k]*direction[k];
  if(dot<0)for(k=0;k<3;k++){double value=triangle[1][k];triangle[1][k]=triangle[2][k];triangle[2][k]=value;}
  convis_clip_emit(triangle,number);
}
static void convis_tetra(double p[4][3],double value[4],int number,int depth)
{
  int neg[4],pos[4],nn=0,np=0,i,j,k;
  double cross[4][3],triangle[3][3],direction[3]={0,0,0};
  for(i=0;i<4;i++) {
    if(!convis_finite(value[i])) return;
    if(value[i]<0)neg[nn++]=i;else pos[np++]=i;
  }
  if(!nn || !np)return;
  /* Resolve a nonlinear thin-plate junction before triangulating it. A
     coarse tetrahedron otherwise spans the reentrant right-angle notch.
     Longest-edge subdivision is display-only and strictly bounded. */
  if(depth<9) {
    double longest=0,mid[3],q[4][3],f[4],cut[4][3],residual=0,scale=0;
    int a=0,b=1,split=0;
    double coord[3]={0,0,0};
    for(i=0;i<4;i++) {
      if(fabs(value[i])>scale)scale=fabs(value[i]);
      for(j=i+1;j<4;j++) {
        double length=0;
        for(k=0;k<3;k++)length+=(p[i][k]-p[j][k])*(p[i][k]-p[j][k]);
        if(length>longest){longest=length;a=i;b=j;}
        if((value[i]<0)!=(value[j]<0)) {
          convis_interpolate(mid,p[i],p[j],value[i],value[j],number);
          for(k=0;k<3;k++)cut[split][k]=mid[k];
          split++;
        }
      }
    }
    /* Test every candidate triangle, rather than just the quad centre:
       errors on opposite sides of a reentrant notch can cancel there. */
    for(i=0;i<split;i++)for(j=i+1;j<split;j++) {
      int third;
      for(third=j;third<split;third++) {
        double error,probe[3];
        for(k=0;k<3;k++)probe[k]=third==j ?
          (cut[i][k]+cut[j][k])/2 : (cut[i][k]+cut[j][k]+cut[third][k])/3;
        error=fabs(convis_eval(number,probe));
        if(error>residual){residual=error;memcpy(coord,probe,sizeof(coord));}
      }
    }
    if(convis_finite(residual) && residual>0.03*scale) {
      /* Do not spend the triangle budget on negligible curvature errors
         at grazing intersections of otherwise smooth tank surfaces. */
      double step=cell_size,gradient=0,h=step*0.001;
      for(k=0;k<3;k++) {
        double saved=coord[k],plus,minus,d;
        coord[k]=saved+h;plus=convis_eval(number,coord);
        coord[k]=saved-h;minus=convis_eval(number,coord);
        coord[k]=saved;d=(plus-minus)/(2*h);gradient+=d*d;
      }
      if(convis_finite(gradient) && residual<=0.03*step*sqrt(gradient))goto emit;
      for(k=0;k<3;k++)mid[k]=(p[a][k]+p[b][k])/2;
      residual=convis_eval(number,mid);
      for(j=0;j<2;j++) {
        int replace=j?a:b;
        for(i=0;i<4;i++){f[i]=value[i];for(k=0;k<3;k++)q[i][k]=p[i][k];}
        f[replace]=residual;for(k=0;k<3;k++)q[replace][k]=mid[k];
        convis_tetra(q,f,number,depth+1);
        if(convis.truncated)return;
      }
      return;
    }
  }
emit:
  for(k=0;k<3;k++){for(i=0;i<np;i++)direction[k]+=p[pos[i]][k]/np;for(i=0;i<nn;i++)direction[k]-=p[neg[i]][k]/nn;}
  if(nn==1 || np==1) {
    int singleton=nn==1?neg[0]:pos[0];int *other=nn==1?pos:neg;
    for(i=0;i<3;i++)convis_interpolate(triangle[i],p[singleton],p[other[i]],value[singleton],value[other[i]],number);
    convis_orient_emit(triangle,direction,number);return;
  }
  for(i=0;i<4;i++)convis_interpolate(cross[i],p[neg[i/2]],p[pos[i%2]],value[neg[i/2]],value[pos[i%2]],number);
  for(k=0;k<3;k++){triangle[0][k]=cross[0][k];triangle[1][k]=cross[1][k];triangle[2][k]=cross[3][k];}
  convis_orient_emit(triangle,direction,number);
  for(k=0;k<3;k++){triangle[0][k]=cross[0][k];triangle[1][k]=cross[3][k];triangle[2][k]=cross[2][k];}
  convis_orient_emit(triangle,direction,number);
}
#define CONVIS_SEARCH 32   /* cells per axis when looking for the surfaces */

static int convis_has_patches(int number)
{
  int row;
  if(patches)for(row=0;row<patch_rows;row++)
    if(patches[7*row]==(REAL)(number+1))return 1;
  return 0;
}
static int convis_mesh_box(double low[3],double high[3])
{
  vertex_id id;int k,found=0;
  FOR_ALL_VERTICES(id) {
    REAL *p=get_coord(id);
    for(k=0;k<3;k++) {
      double x=(double)p[k];
      if(!convis_finite(x))return 0;
      if(!found || x<low[k])low[k]=x;
      if(!found || x>high[k])high[k]=x;
    }
    found=1;
  }
  return found;
}
/* A one-sided constraint is a wall of this model if the whole mesh is on
   its legal side. */
static int convis_mesh_inside(int number)
{
  vertex_id id;int k;
  FOR_ALL_VERTICES(id) {
    double p[3],value,inside;
    for(k=0;k<3;k++)p[k]=(double)get_coord(id)[k];
    value=convis_eval(number,p);
    if(!convis_finite(value))return 0;
    inside=get_constraint(number)->attr&NONPOSITIVE?-value:value;
    if(inside<0 && -inside>1e-2*cell_size*convis_slope(number,p,value))return 0;
  }
  return 1;
}
/* Choose the automatic box. Look for every surface in a wide region first.
   A side where a surface ends keeps the whole surface; a side where it runs
   on, as a tube does along its axis, is cut a little beyond the mesh. */
static int convis_auto_box(const int *selected)
{
  double mesh_low[3]={0,0,0},mesh_high[3]={0,0,0},low[3],high[3],size=0,extent=0,margin;
  int s,c,g,i,j,k,axis,side,n=CONVIS_SEARCH,m=CONVIS_SEARCH+1,found_mesh;
  double *value=(double *)malloc((size_t)m*m*m*sizeof(double));
  if(!value)return 0;
  found_mesh=convis_mesh_box(mesh_low,mesh_high);
  for(k=0;k<3;k++) {
    if(mesh_high[k]-mesh_low[k]>size)size=mesh_high[k]-mesh_low[k];
    if(fabs(mesh_low[k])>extent)extent=fabs(mesh_low[k]);
    if(fabs(mesh_high[k])>extent)extent=fabs(mesh_high[k]);
  }
  if(!(extent>0))extent=1;
  if(!(size>0))size=extent;
  /* A model far from the origin is searched around itself. */
  for(k=0;k<3;k++) {
    double centre=extent>4*size?(mesh_low[k]+mesh_high[k])/2:0;
    double half=extent>4*size?4*size:2*extent;
    low[k]=centre-half;high[k]=centre+half;
  }
  margin=0.15*size;
  for(k=0;k<3;k++) {
    convis.low[k]=found_mesh?mesh_low[k]-margin:-extent;
    convis.high[k]=found_mesh?mesh_high[k]+margin:extent;
  }
  memset(trimmed,0,sizeof(trimmed));
  for(s=0;s<CONVIS_MAX_SURFACES;s++)if(selected[s]>0) {
    int first[3]={n,n,n},last[3]={-1,-1,-1},near_mesh=0;
    double box[3][2];
    c=selected[s]-1;
    for(k=0;k<m;k++) {
      if(bridge_cancel_point()){free(value);return 0;}
      for(j=0;j<m;j++)for(i=0;i<m;i++) {
        double p[3];int index[3]={i,j,k};
        for(axis=0;axis<3;axis++)p[axis]=low[axis]+(high[axis]-low[axis])*index[axis]/n;
        value[(k*m+j)*m+i]=convis_eval(c,p);
      }
    }
    for(k=0;k<n;k++)for(j=0;j<n;j++)for(i=0;i<n;i++) {
      int index[3]={i,j,k},neg=0,pos=0,bad=0,corner,inside=1;
      double p[3];
      for(corner=0;corner<8;corner++) {
        double f=value[((k+(corner>>2))*m+j+((corner>>1)&1))*m+i+(corner&1)];
        if(!convis_finite(f))bad=1;else if(f<0)neg=1;else pos=1;
      }
      if(bad || !neg || !pos)continue;
      /* Parts that the guards remove do not enlarge the box. */
      for(g=0;g<guard_count && inside;g++)if(guards[g]!=c) {
        double f;
        for(axis=0;axis<3;axis++)p[axis]=low[axis]+(high[axis]-low[axis])*(index[axis]+0.5)/n;
        f=convis_eval(guards[g],p);
        if(!convis_finite(f)){inside=0;break;}
        if(get_constraint(guards[g])->attr&NONPOSITIVE)f=-f;
        if(f<0 && -f>1.8*(high[0]-low[0])/n*convis_slope(guards[g],p,
            get_constraint(guards[g])->attr&NONPOSITIVE?-f:f))inside=0;
      }
      if(!inside)continue;
      for(axis=0;axis<3;axis++) {
        if(index[axis]<first[axis])first[axis]=index[axis];
        if(index[axis]>last[axis])last[axis]=index[axis];
      }
    }
    if(last[0]<0)continue;
    for(axis=0;axis<3;axis++)for(side=0;side<2;side++) {
      double h=(high[axis]-low[axis])/n;
      int open=side?last[axis]>=n-1:first[axis]<=0;
      box[axis][side]=low[axis]+h*(side?last[axis]+1:first[axis]);
      if(open && found_mesh) {
        trimmed[axis][side]=1;
        box[axis][side]=side?mesh_high[axis]+margin:mesh_low[axis]-margin;
      }
    }
    /* A surface that misses the cut box altogether is shown in full. */
    for(axis=0,near_mesh=1;axis<3;axis++)
      if(!(box[axis][0]<box[axis][1]))near_mesh=0;
    for(axis=0;axis<3;axis++) {
      double h=(high[axis]-low[axis])/n;
      if(!near_mesh) {
        box[axis][0]=low[axis]+h*first[axis];box[axis][1]=low[axis]+h*(last[axis]+1);
      }
      if(box[axis][0]<convis.low[axis])convis.low[axis]=box[axis][0];
      if(box[axis][1]>convis.high[axis])convis.high[axis]=box[axis][1];
    }
  }
  free(value);
  return 1;
}
/* The liquid moved past a side that was cut for it. */
static int convis_outgrown(void)
{
  double low[3],high[3];int k;
  if(!sampled || !convis_mesh_box(low,high))return 0;
  for(k=0;k<3;k++) {
    if(trimmed[k][0] && low[k]<convis.low[k])return 1;
    if(trimmed[k][1] && high[k]>convis.high[k])return 1;
  }
  return 0;
}
/* Cells per axis. An automatic box gets cubes of one size on a lattice through
   the origin, so walls on coordinate planes fall on grid points and a short
   axis costs fewer triangles. */
static void convis_lattice(int n,int automatic,const double low[3],const double high[3],int cells[3])
{
  int k;
  if(!automatic) {
    for(k=0;k<3;k++) {
      cells[k]=n;convis.low[k]=low[k];convis.high[k]=high[k];
      if(k==0 || (high[k]-low[k])/n<cell_size)cell_size=(high[k]-low[k])/n;
    }
    return;
  }
  cell_size=0;
  for(k=0;k<3;k++)if((high[k]-low[k])/(n-2)>cell_size)cell_size=(high[k]-low[k])/(n-2);
  for(k=0;k<3;k++) {
    double first=floor(low[k]/cell_size+1e-9);
    cells[k]=(int)(ceil(high[k]/cell_size-1e-9)-first);
    if(cells[k]<2)cells[k]=2;
    if(cells[k]>n)cells[k]=n;
    convis.low[k]=first*cell_size;convis.high[k]=(first+cells[k])*cell_size;
  }
}
static void convis_node(double p[3],const int index[3],const int cells[3])
{
  int k;
  for(k=0;k<3;k++)p[k]=convis.low[k]+(convis.high[k]-convis.low[k])*index[k]/cells[k];
}
/* Do two constraints have the same zero set? Their signs must agree, or all
   be opposite, on the grid that sample_grid holds for constraint c, and the
   roots of c must be roots of the other. */
static int convis_same_surface(int c,int other,const int cells[3])
{
  int i,j,k,axis,sense=0,roots=0;
  size_t nx=cells[0]+1,ny=cells[1]+1;
  for(k=0;k<=cells[2];k++)for(j=0;j<=cells[1];j++)for(i=0;i<=cells[0];i++) {
    int index[3]={i,j,k},agree;
    double p[3],q[3],root[3],b,a=(double)sample_grid[(k*ny+j)*nx+i];
    convis_node(p,index,cells);
    b=convis_eval(other,p);
    if(convis_finite(a)!=convis_finite(b))return 0;
    if(!convis_finite(a))continue;
    agree=(a<0)==(b<0)?1:-1;
    if(sense && agree!=sense) {
      /* The sign of a value at the wall itself says nothing. */
      if(fabs(a)>1e-5*cell_size*convis_slope(c,p,a) ||
         fabs(b)>1e-5*cell_size*convis_slope(other,p,b))return 0;
    } else if(!sense && fabs(a)>1e-5*cell_size*convis_slope(c,p,a))sense=agree;
    if(roots<64)for(axis=0;axis<3;axis++) {
      static const int step[3][3]={{1,0,0},{0,1,0},{0,0,1}};
      double f;
      if(index[axis]>=cells[axis])continue;
      f=(double)sample_grid[((k+step[axis][2])*ny+j+step[axis][1])*nx+i+step[axis][0]];
      if(!convis_finite(f) || (f<0)==(a<0))continue;
      memcpy(q,p,sizeof(q));q[axis]+=(convis.high[axis]-convis.low[axis])/cells[axis];
      convis_interpolate(root,p,q,a,f,c);
      f=convis_eval(other,root);
      if(!convis_finite(f) || fabs(f)>1e-5*cell_size*convis_slope(other,root,f))return 0;
      roots++;
    }
  }
  return roots>0;
}
/* The shell asks for walls to be shown until the user or the file says
   otherwise. Other clients do not set this and see the old behaviour. */
static int convis_default_on(void)
{
  static int on=-1;
  if(on<0) {char *mode=getenv("EVOLVER_CONSTRAINT_PREVIEW");on=mode && !strcmp(mode,"auto");}
  return on;
}
/* An error stops a preview that was asked for. The default preview just
   stays away: it must never spoil a load. */
static int convis_fail(int automatic,int code,char *text)
{
  convis_reset();
  if(!automatic)kb_error(code,text,RECOVERABLE);
  return 0;
}
int convis_prepare(void)
{
  struct array *config=convis_array("gui_constraint_view",REAL_TYPE,10);
  struct array *numbers=convis_array("gui_constraint_numbers",INTEGER_TYPE,CONVIS_MAX_SURFACES);
  struct array *patch_array=convis_patch_array();
  REAL settings[10];
  int selected[CONVIS_MAX_SURFACES],drawn[CONVIS_MAX_SURFACES],cells[3];
  int automatic=0,auto_box,n,i,j,k,s,c,cell,t,v,axis,drawn_count;
  double box_low[3],box_high[3];
  unsigned long long hash=1469598103934665603ULL;
  unsigned long builds=convis.builds;
  size_t points,nx,ny;
  static const int corner[8][3]={{0,0,0},{1,0,0},{0,1,0},{1,1,0},{0,0,1},{1,0,1},{0,1,1},{1,1,1}};
  static const int tetra[6][4]={{0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7}};
  convis.enabled=0;
  if(!convis_supported())return 0;
  memset(settings,0,sizeof(settings));memset(selected,0,sizeof(selected));
  if(config && numbers) {
    memcpy(settings,(char *)config+config->datastart,sizeof(settings));
    memcpy(selected,(char *)numbers+numbers->datastart,sizeof(selected));
  }
  if(settings[0]!=1) {
    /* Enabled 0 with refresh serial 0 is a layout that a file prepared and
       nobody has switched. Any other serial is a decision to hide. */
    if(settings[0]!=0 || settings[9]!=0 || !convis_default_on())return 0;
    automatic=1;
    if(!config || !numbers) {
      settings[1]=32;settings[8]=-1;
      for(i=0,s=0;i<web.maxcon && s<CONVIS_MAX_SURFACES;i++)
        if((get_constraint(i)->attr&IN_USE) && convis_formula_ok(i,1))selected[s++]=i+1;
      if(!s)return 0;
    }
  }
  if(!convis_finite((double)settings[1]) || settings[1]<16 || settings[1]>64 ||
      settings[1]!=(int)settings[1] || (int)settings[1]%2)
    return convis_fail(automatic,3500,"Constraint preview resolution must be an even integer from 16 to 64.\n");
  n=(int)settings[1];
  hash=convis_hash_bytes(hash,&automatic,sizeof(automatic));
  hash=convis_hash_bytes(hash,settings,sizeof(settings));
  hash=convis_hash_bytes(hash,selected,sizeof(selected));
  if(patch_array) {
    hash=convis_hash_bytes(hash,&patch_array->datacount,sizeof(patch_array->datacount));
    hash=convis_hash_bytes(hash,(char *)patch_array+patch_array->datastart,patch_array->datacount*sizeof(REAL));
  }
  /* Scalar header parameters affect formulas; mesh motion does not. Cache
     the sampling box as well so evolution never triggers repeated sampling. */
  for(i=0;i<web.global_count;i++) {
    struct global *g=globals(i);
    if((g->flags&ORDINARY_PARAM) && !(g->flags&ARRAY_PARAM))
      hash=convis_hash_bytes(hash,&g->value.real,sizeof(REAL));
  }
  if(sampled && sampled_hash==hash && convis.complete && !convis_outgrown()) {convis.enabled=1;return 1;}
  convis_reset();convis.builds=builds+1;convis.resolution=convis.requested=n;
  if(patch_array) {
    if(patch_array->dim!=2 || patch_array->sizes[0]<1 || patch_array->sizes[0]>CONVIS_MAX_PATCHES || patch_array->sizes[1]!=7)
      return convis_fail(automatic,3505,"Constraint preview patches must be real[N][7] with N from 1 to 1024.\n");
    patches=(REAL *)((char *)patch_array+patch_array->datastart);
    patch_rows=patch_array->sizes[0];
    for(i=0;i<patch_rows;i++)if(patches[7*i]!=0) {
      REAL tag=patches[7*i];
      if(!convis_finite((double)tag) || tag<1 || tag>web.maxcon || tag!=(int)tag ||
          !(get_constraint((int)tag-1)->attr&IN_USE))
        return convis_fail(automatic,3505,"Constraint preview patches need declared constraint numbers plus one.\n");
      for(k=0;k<3;k++)if(!convis_finite((double)patches[7*i+1+2*k]) ||
          !convis_finite((double)patches[7*i+2+2*k]) || patches[7*i+1+2*k]>patches[7*i+2+2*k])
        return convis_fail(automatic,3505,"Constraint preview patch bounds must be finite and nondecreasing.\n");
    }
  }
  c=convis_finite((double)settings[8]) && settings[8]>=-1 && settings[8]<=web.maxcon ? (int)settings[8] : -2;
  if(settings[8]!=(REAL)c || (c>0 && (!(get_constraint(c-1)->attr&IN_USE) ||
       !(get_constraint(c-1)->attr&(NONPOSITIVE|NONNEGATIVE)) || !convis_formula_ok(c-1,automatic))))
    return convis_fail(automatic,3501,"Constraint preview clipping needs an existing one-sided constraint, zero for none or -1 for automatic.\n");
  convis.clip_constraint=c-1;
  for(s=0;s<CONVIS_MAX_SURFACES;s++)if(selected[s]) {
    if(selected[s]<0)
      return convis_fail(automatic,3504,"Constraint preview numbers must be nonnegative.\n");
    if(selected[s]>web.maxcon || !(get_constraint(selected[s]-1)->attr&IN_USE))
      return convis_fail(automatic,3504,"Constraint preview names an undeclared constraint.\n");
    /* The manifest marks these, so the panel can say why nothing is drawn. */
    if(!convis_formula_ok(selected[s]-1,automatic))selected[s]=0;
  }
  for(k=0;k<3;k++){box_low[k]=(double)settings[2+2*k];box_high[k]=(double)settings[3+2*k];}
  auto_box=1;
  for(k=0;k<3;k++)if(box_low[k]!=0 || box_high[k]!=0)auto_box=0;
  if(!auto_box)for(k=0;k<3;k++)
    if(!convis_finite(box_low[k]) || !convis_finite(box_high[k]) || !(box_high[k]>box_low[k]))
      return convis_fail(automatic,3502,"Constraint preview bounds must be finite and increasing on every axis.\n");
  /* A length for the tolerances below until the grid is known. */
  if(auto_box) {
    double low[3]={0,0,0},high[3]={0,0,0};
    convis_mesh_box(low,high);cell_size=0;
    for(k=0;k<3;k++)if((high[k]-low[k])/n>cell_size)cell_size=(high[k]-low[k])/n;
    if(!(cell_size>0))cell_size=1.0/n;
  } else {
    cell_size=(box_high[0]-box_low[0])/n;
    for(k=1;k<3;k++)if((box_high[k]-box_low[k])/n<cell_size)cell_size=(box_high[k]-box_low[k])/n;
  }
  guard_count=0;
  if(convis.clip_constraint>=0)guards[guard_count++]=convis.clip_constraint;
  else if(convis.clip_constraint==-2)
    for(i=0;i<web.maxcon && guard_count<CONVIS_MAX_SURFACES;i++) {
      struct constraint *con=get_constraint(i);
      if((con->attr&IN_USE) && (con->attr&(NONPOSITIVE|NONNEGATIVE)) &&
          convis_formula_ok(i,automatic) && convis_mesh_inside(i))guards[guard_count++]=i;
    }
  memcpy(convis.selected,selected,sizeof(selected));
  convis.guard_count=guard_count;memcpy(convis.guards,guards,sizeof(guards));
  if(auto_box) {
    if(!convis_auto_box(selected)) {convis_reset();return 0;}
    memcpy(box_low,convis.low,sizeof(box_low));memcpy(box_high,convis.high,sizeof(box_high));
  } else memset(trimmed,0,sizeof(trimmed));
  points=(size_t)(n+1)*(n+1)*(n+1);
  sample_grid=(REAL *)malloc(points*sizeof(REAL));
  convis.triangles=(struct convis_triangle *)malloc(CONVIS_MAX_TRIANGLES*sizeof(struct convis_triangle));
  if(!sample_grid || !convis.triangles)
    return convis_fail(automatic,3503,"Cannot allocate constraint preview buffers.\n");
resample:
  convis_lattice(n,auto_box,box_low,box_high,cells);convis.resolution=n;
  nx=cells[0]+1;ny=cells[1]+1;
  convis.count=convis.dropped=0;convis.truncated=0;
  convis.coincident_count=0;drawn_count=0;
  for(s=0;s<CONVIS_MAX_SURFACES;s++) {
    int junctions,same=-1;
    if(selected[s]==0)continue;
    c=selected[s]-1;
    /* Smooth surfaces keep their conforming base tessellation. Local
       subdivision is needed for abs/min/max plate edges and junctions. */
    junctions=convis_has_junctions(get_constraint(c)->formula);
    for(k=0;k<=cells[2];k++) {
      if(bridge_cancel_point()){convis_reset();return 0;}
      for(j=0;j<=cells[1];j++)for(i=0;i<=cells[0];i++) {
        int index[3]={i,j,k};double p[3];
        convis_node(p,index,cells);
        sample_grid[(k*ny+j)*nx+i]=(REAL)convis_eval(c,p);
      }
    }
    /* Constraints that follow one wall are drawn once, under the first. */
    for(i=0;i<drawn_count && same<0;i++) {
      if(drawn[i]==c)same=c;
      else if(!convis_has_patches(c) && !convis_has_patches(drawn[i]) &&
          convis_same_surface(c,drawn[i],cells))same=drawn[i];
    }
    if(same>=0) {
      if(same!=c) {
        convis.coincident[convis.coincident_count][0]=c;
        convis.coincident[convis.coincident_count++][1]=same;
      }
      continue;
    }
    drawn[drawn_count++]=c;
    for(k=0;k<cells[2] && !convis.truncated;k++)for(j=0;j<cells[1] && !convis.truncated;j++)for(i=0;i<cells[0] && !convis.truncated;i++) {
      double p[8][3],value[8];
      for(cell=0;cell<8;cell++) {
        int index[3]={i+corner[cell][0],j+corner[cell][1],k+corner[cell][2]};
        convis_node(p[cell],index,cells);
        value[cell]=(double)sample_grid[(index[2]*ny+index[1])*nx+index[0]];
        if(!convis_finite(value[cell]))convis.dropped++;
      }
      for(t=0;t<6;t++) {
        double q[4][3],f[4];
        for(v=0;v<4;v++){for(axis=0;axis<3;axis++)q[v][axis]=p[tetra[t][v]][axis];f[v]=value[tetra[t][v]];}
        convis_tetra(q,f,c,junctions?0:9);
      }
    }
    if(convis.truncated)break;
  }
  /* Retry the entire preview instead of presenting a spatially chopped
     surface and starving every constraint later in the selection. */
  if(convis.truncated && n>16){n=(n*3/8)*2;if(n<16)n=16;goto resample;}
  if(convis.truncated)convis.count=0;
  free(sample_grid);sample_grid=NULL;
  convis.automatic=automatic;
  convis.complete=convis.enabled=sampled=1;sampled_hash=hash;return 1;
}
#endif
