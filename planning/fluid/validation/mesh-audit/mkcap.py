#!/usr/bin/env python3
"""Coarse 18-facet spherical-cap seed on plane z=0; usage: mkcap.py V theta G out.fe
G>0 sessile (gravity toward plate), G<0 pendant mirrored onto the floor."""
import math,sys
V=float(sys.argv[1]); thd=float(sys.argv[2]); G=float(sys.argv[3]); out=sys.argv[4]
th=math.radians(thd)
R=(3*V/(math.pi*(2-3*math.cos(th)+math.cos(th)**3)))**(1/3)
r=R*math.sin(th); h=R*(1-math.cos(th)); zc=h-R
n=6; L=[]
L.append("// %s: hand-optimized cap V=%.15g theta=%g G=%g"%(out,V,thd,G))
L.append("parameter angle = %g"%thd)
L.append("gravity_constant %g"%G)
L.append("#define WALLT (-cos(angle*pi/180))")
L.append("constraint 1\nformula: z = 0\nenergy:\ne1: -(WALLT*y)\ne2: 0\ne3: 0")
L.append("vertices"); vid=1; ring=[]; mid=[]
for k in range(n):
    a=2*math.pi*k/n; L.append("%d %.15g %.15g 0 constraint 1"%(vid,r*math.cos(a),r*math.sin(a))); ring.append(vid); vid+=1
t=th/2
for k in range(n):
    a=2*math.pi*(k+0.5)/n; rr=R*math.sin(t); z=zc+R*math.cos(t)
    L.append("%d %.15g %.15g %.15g"%(vid,rr*math.cos(a),rr*math.sin(a),z)); mid.append(vid); vid+=1
top=vid; L.append("%d 0 0 %.15g"%(vid,h)); vid+=1
L.append("edges"); E={}; eid=[1]
def edge(a,b,extra=""):
    L.append("%d %d %d %s"%(eid[0],a,b,extra)); E[(a,b)]=eid[0]; eid[0]+=1
for k in range(n): edge(ring[k],ring[(k+1)%n],"constraint 1")
for k in range(n): edge(ring[k],mid[k]); edge(ring[(k+1)%n],mid[k])
for k in range(n): edge(mid[k],mid[(k+1)%n])
for k in range(n): edge(mid[k],top)
e=lambda a,b: E[(a,b)] if (a,b) in E else -E[(b,a)]
L.append("faces"); fid=1; F=[]
for k in range(n):
    a,b,m,m2=ring[k],ring[(k+1)%n],mid[k],mid[(k+1)%n]
    for tri in ((a,b,m),(b,m2,m),(m,m2,top)):
        L.append("%d %d %d %d"%(fid,e(tri[0],tri[1]),e(tri[1],tri[2]),e(tri[2],tri[0]))); F.append(fid); fid+=1
L.append("bodies"); L.append("1 %s volume %.15g density 1"%(" ".join(map(str,F)),V))
L.append("read")
open(out,"w").write("\n".join(L)+"\n")
