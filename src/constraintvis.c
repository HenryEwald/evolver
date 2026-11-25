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
  if(!(settings[1]>=16 && settings[1]<=64 && settings[8]>=0 && settings[8]<=web.maxcon))return 0;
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
  patches=NULL;patch_rows=0;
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
static void convis_guard_emit(double p[3][3],int number)
{
  double polygon[6][3],triangle[3][3],value[3];
  int i,j,k,count=0;
  struct constraint *clip;
  REAL coord[MAXCOORD];
  if(convis.clip_constraint<0 || convis.clip_constraint==number) {convis_emit(p,number);return;}
  clip=get_constraint(convis.clip_constraint);
  for(i=0;i<3;i++) {
    memset(coord,0,sizeof(coord));for(k=0;k<3;k++)coord[k]=(REAL)p[i][k];
    value[i]=(double)eval(clip->formula,coord,NULLID,NULL);
    if(clip->attr&NONPOSITIVE)value[i]=-value[i];
    if(!convis_finite(value[i])) {convis.dropped++;return;}
  }
  for(i=0;i<3;i++) {
    j=(i+1)%3;
    if(value[i]>=0) {for(k=0;k<3;k++)polygon[count][k]=p[i][k];count++;}
    if((value[i]<0)!=(value[j]<0)) {
      double t=value[i]/(value[i]-value[j]);
      for(k=0;k<3;k++)polygon[count][k]=p[i][k]+t*(p[j][k]-p[i][k]);
      count++;
    }
  }
  for(i=1;i+1<count;i++) {
    for(k=0;k<3;k++){triangle[0][k]=polygon[0][k];triangle[1][k]=polygon[i][k];triangle[2][k]=polygon[i+1][k];}
    convis_emit(triangle,number);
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
      convis_guard_emit(triangle,number);
    }
  }
  if(!matched)convis_guard_emit(p,number);
}
static void convis_interpolate(double out[3],double a[3],double b[3],double fa,double fb,int number)
{
  /* A linear value interpolation across abs/min/max fields invents large
     shoulders on thin plates. Bracket the actual engine zero instead. */
  double low=0,high=1,t=fa/(fa-fb),f;int k,it;
  REAL coord[MAXCOORD];
  for(it=0;it<24;it++) {
    memset(coord,0,sizeof(coord));
    for(k=0;k<3;k++)coord[k]=(REAL)(a[k]+t*(b[k]-a[k]));
    f=(double)eval(get_constraint(number)->formula,coord,NULLID,NULL);
    if(!convis_finite(f) || f==0)break;
    if((f<0)==(fa<0))low=t;else high=t;
    t=(low+high)/2;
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
    REAL coord[MAXCOORD];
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
        double error;REAL probe[MAXCOORD];
        memset(probe,0,sizeof(probe));
        for(k=0;k<3;k++)probe[k]=(REAL)(third==j ?
          (cut[i][k]+cut[j][k])/2 : (cut[i][k]+cut[j][k]+cut[third][k])/3);
        error=fabs((double)eval(get_constraint(number)->formula,probe,NULLID,NULL));
        if(error>residual){residual=error;memcpy(coord,probe,sizeof(coord));}
      }
    }
    if(convis_finite(residual) && residual>0.03*scale) {
      double step=(convis.high[0]-convis.low[0])/convis.resolution;
      double gradient=0,h;
      /* Do not spend the triangle budget on negligible curvature errors
         at grazing intersections of otherwise smooth tank surfaces. */
      for(k=1;k<3;k++) {
        double spacing=(convis.high[k]-convis.low[k])/convis.resolution;
        if(spacing<step)step=spacing;
      }
      h=step*0.001;
      for(k=0;k<3;k++) {
        REAL saved=coord[k];double plus,minus,d;
        coord[k]=saved+h;plus=(double)eval(get_constraint(number)->formula,coord,NULLID,NULL);
        coord[k]=saved-h;minus=(double)eval(get_constraint(number)->formula,coord,NULLID,NULL);
        coord[k]=saved;d=(plus-minus)/(2*h);gradient+=d*d;
      }
      if(convis_finite(gradient) && residual<=0.03*step*sqrt(gradient))goto emit;
      for(k=0;k<3;k++)mid[k]=(p[a][k]+p[b][k])/2;
      memset(coord,0,sizeof(coord));for(k=0;k<3;k++)coord[k]=(REAL)mid[k];
      residual=(double)eval(get_constraint(number)->formula,coord,NULLID,NULL);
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
int convis_prepare(void)
{
  struct array *config=convis_array("gui_constraint_view",REAL_TYPE,10);
  struct array *numbers=convis_array("gui_constraint_numbers",INTEGER_TYPE,CONVIS_MAX_SURFACES);
  struct array *patch_array=convis_patch_array();
  REAL *settings;
  int *selected;
  int n,size,i,j,k,s,c,cell,t,v,axis;
  unsigned long long hash=1469598103934665603ULL;
  unsigned long builds=convis.builds;
  size_t points;
  static const int corner[8][3]={{0,0,0},{1,0,0},{0,1,0},{1,1,0},{0,0,1},{1,0,1},{0,1,1},{1,1,1}};
  static const int tetra[6][4]={{0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7}};
  convis.enabled=0;
  if(!config || !numbers || !convis_supported()) return 0;
  settings=(REAL *)((char *)config+config->datastart);
  selected=(int *)((char *)numbers+numbers->datastart);
  if(settings[0]!=1)return 0;
  if(!convis_finite((double)settings[1]) || settings[1]<16 || settings[1]>64) {
    kb_error(3500,"Constraint preview resolution must be an even integer from 16 to 64.\n",RECOVERABLE);return 0;
  }
  n=(int)settings[1];
  if(settings[1]!=n || n%2) {
    kb_error(3500,"Constraint preview resolution must be an even integer from 16 to 64.\n",RECOVERABLE);return 0;
  }
  hash=convis_hash_bytes(hash,settings,10*sizeof(REAL));
  hash=convis_hash_bytes(hash,selected,CONVIS_MAX_SURFACES*sizeof(int));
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
  if(sampled && sampled_hash==hash && convis.complete) {convis.enabled=1;return 1;}
  convis_reset();convis.builds=builds+1;convis.resolution=n;
  if(patch_array) {
    if(patch_array->dim!=2 || patch_array->sizes[0]<1 || patch_array->sizes[0]>CONVIS_MAX_PATCHES || patch_array->sizes[1]!=7) {
      kb_error(3505,"Constraint preview patches must be real[N][7] with N from 1 to 1024.\n",RECOVERABLE);return 0;
    }
    patches=(REAL *)((char *)patch_array+patch_array->datastart);
    patch_rows=patch_array->sizes[0];
    for(i=0;i<patch_rows;i++)if(patches[7*i]!=0) {
      REAL tag=patches[7*i];
      if(!convis_finite((double)tag) || tag<1 || tag>web.maxcon || tag!=(int)tag ||
          !(get_constraint((int)tag-1)->attr&IN_USE)) {
        kb_error(3505,"Constraint preview patches need declared constraint numbers plus one.\n",RECOVERABLE);return 0;
      }
      for(k=0;k<3;k++)if(!convis_finite((double)patches[7*i+1+2*k]) ||
          !convis_finite((double)patches[7*i+2+2*k]) || patches[7*i+1+2*k]>patches[7*i+2+2*k]) {
        kb_error(3505,"Constraint preview patch bounds must be finite and nondecreasing.\n",RECOVERABLE);return 0;
      }
    }
  }
  if(!convis_finite((double)settings[8]) || settings[8]<0 || settings[8]>web.maxcon) {
    kb_error(3501,"Constraint preview clipping needs an existing one-sided constraint or zero for none.\n",RECOVERABLE);return 0;
  }
  convis.clip_constraint=(int)settings[8]-1;
  if(settings[8]!=(REAL)(convis.clip_constraint+1) || convis.clip_constraint>=web.maxcon ||
      (convis.clip_constraint>=0 && (!(get_constraint(convis.clip_constraint)->attr&IN_USE) ||
       !(get_constraint(convis.clip_constraint)->attr&(NONPOSITIVE|NONNEGATIVE))))) {
    kb_error(3501,"Constraint preview clipping needs an existing one-sided constraint or zero for none.\n",RECOVERABLE);return 0;
  }
  for(k=0;k<3;k++){convis.low[k]=(double)settings[2+2*k];convis.high[k]=(double)settings[3+2*k];}
  if(convis.low[0]==0 && convis.high[0]==0 && convis.low[1]==0 && convis.high[1]==0 && convis.low[2]==0 && convis.high[2]==0) {
    vertex_id id;double extent=0;
    FOR_ALL_VERTICES(id) {REAL *p=get_coord(id);for(k=0;k<3;k++)if(fabs((double)p[k])>extent)extent=fabs((double)p[k]);}
    if(!(extent>0))extent=1;
    for(k=0;k<3;k++){convis.low[k]=-2*extent;convis.high[k]=2*extent;}
  }
  for(k=0;k<3;k++)if(!convis_finite(convis.low[k]) || !convis_finite(convis.high[k]) || !(convis.high[k]>convis.low[k])) {
    kb_error(3502,"Constraint preview bounds must be finite and increasing on every axis.\n",RECOVERABLE);return 0;
  }
  size=n+1;points=(size_t)size*size*size;
  sample_grid=(REAL *)malloc(points*sizeof(REAL));
  convis.triangles=(struct convis_triangle *)malloc(CONVIS_MAX_TRIANGLES*sizeof(struct convis_triangle));
  if(!sample_grid || !convis.triangles){convis_reset();kb_error(3503,"Cannot allocate constraint preview buffers.\n",RECOVERABLE);return 0;}
resample:
  size=n+1;convis.resolution=n;
  convis.count=convis.dropped=0;convis.truncated=0;
  for(s=0;s<CONVIS_MAX_SURFACES;s++) {
    struct constraint *constraint;
    int junctions;
    if(selected[s]==0)continue;
    if(selected[s]<0) {
      kb_error(3504,"Constraint preview numbers must be nonnegative.\n",RECOVERABLE);return 0;
    }
    c=selected[s]-1;
    if(c>=web.maxcon || !(get_constraint(c)->attr&IN_USE)) {
      kb_error(3504,"Constraint preview names an undeclared constraint.\n",RECOVERABLE);return 0;
    }
    constraint=get_constraint(c);
    /* Smooth surfaces keep their conforming base tessellation. Local
       subdivision is needed for abs/min/max plate edges and junctions. */
    junctions=convis_has_junctions(constraint->formula);
    for(k=0;k<size;k++) {
      if(bridge_cancel_point()){convis_reset();return 0;}
      for(j=0;j<size;j++)for(i=0;i<size;i++) {
        REAL coord[MAXCOORD];memset(coord,0,sizeof(coord));
        coord[0]=(REAL)(convis.low[0]+(convis.high[0]-convis.low[0])*i/n);
        coord[1]=(REAL)(convis.low[1]+(convis.high[1]-convis.low[1])*j/n);
        coord[2]=(REAL)(convis.low[2]+(convis.high[2]-convis.low[2])*k/n);
        sample_grid[((size_t)k*size+j)*size+i]=eval(constraint->formula,coord,NULLID,NULL);
      }
    }
    for(k=0;k<n && !convis.truncated;k++)for(j=0;j<n && !convis.truncated;j++)for(i=0;i<n && !convis.truncated;i++) {
      double p[8][3],value[8];
      for(cell=0;cell<8;cell++) {
        int index[3]={i+corner[cell][0],j+corner[cell][1],k+corner[cell][2]};
        for(axis=0;axis<3;axis++)p[cell][axis]=convis.low[axis]+(convis.high[axis]-convis.low[axis])*index[axis]/n;
        value[cell]=(double)sample_grid[((size_t)index[2]*size+index[1])*size+index[0]];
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
  if(convis.truncated && n>16){n=(n/4)*2;if(n<16)n=16;goto resample;}
  if(convis.truncated)convis.count=0;
  free(sample_grid);sample_grid=NULL;
  convis.complete=convis.enabled=sampled=1;sampled_hash=hash;return 1;
}
#endif
