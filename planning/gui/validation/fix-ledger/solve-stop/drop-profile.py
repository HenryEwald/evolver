# axisymmetric sessile drop: tension 1, load B, contact angle th (90 deg here), volume V -> energy, height, radius
import math,sys
def shoot(k,B,th,n=20000):          # k: curvature at apex; arc-length RK4 until phi = th
    r=z=phi=V=A=G=0.0; ds=None; L=6/math.sqrt(B)*(1+20) ; ds=L/n
    def f(y):
        r,z,p,V,A,M=y; s,c=math.sin(p),math.cos(p); q=k if r<1e-9 else 2*k+B*z-s/r
        return (c,s,q,math.pi*r*r*s,2*math.pi*r,math.pi*r*r*s*z)
    y=(0.0,)*6
    for i in range(20*n):
        a=f(y); b=f([u+ds/2*v for u,v in zip(y,a)]); c=f([u+ds/2*v for u,v in zip(y,b)]); d=f([u+ds*v for u,v in zip(y,c)])
        w=tuple(u+ds/6*(p+2*q+2*r+s) for u,p,q,r,s in zip(y,a,b,c,d))
        if w[2]>=th: t=(th-y[2])/(w[2]-y[2]); return tuple(u+t*(v-u) for u,v in zip(y,w))
        y=w
B,V,th=float(sys.argv[1]),float(sys.argv[2]),math.radians(float(sys.argv[3])); lo,hi=-650.0,3.0
for _ in range(60):
    m=(lo+hi)/2; y=shoot(math.exp(m),B,th,int(sys.argv[4]))
    if y[3]>V: lo=m
    else: hi=m
r,z,p,v,A,M=y; print('YL volume %.8g radius %.6g height %.6g energy %.8g'%(v,r,z,A-math.cos(th)*math.pi*r*r+B*(z*v-M)))
