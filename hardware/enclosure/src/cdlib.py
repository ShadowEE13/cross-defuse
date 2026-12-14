"""Cross Defuse 炸彈盒：STL 產生用的共用函式（單位 mm）。
A. 面板片 160×80×3：8 個測試孔（40 mm 一格）
B. 底板格子片：M3 孔座（底部六角螺帽槽）＋十字肋條 3×8
"""
import math, struct, sys
import numpy as np

class Mesh:
    def __init__(self): self.v=[]; self.idx={}; self.f=[]
    def vid(self,p):
        k=tuple(round(c,6) for c in p)
        if k not in self.idx: self.idx[k]=len(self.v); self.v.append(k)
        return self.idx[k]
    def tri(self,a,b,c): self.f.append((self.vid(a),self.vid(b),self.vid(c)))

def circle(cx,cy,r,n=96,a0=0.0):
    return [(cx+r*math.cos(a0+2*math.pi*i/n), cy+r*math.sin(a0+2*math.pi*i/n)) for i in range(n)]

def dhole(cx,cy,r,flat,n=96):
    # 圓孔＋前後（y 方向）切平，兩平面距離 flat
    h=flat/2; pts=[]
    for i in range(n):
        a=2*math.pi*i/n; x,y=r*math.cos(a), r*math.sin(a)
        if abs(y)>h:  # 投影到平面上（從中心看仍是星形）
            s=h/abs(y); x,y=x*s,y*s
        pts.append((cx+x,cy+y))
    return pts

def hexagon(cx,cy,af):
    R=af/math.sqrt(3)
    return [(cx+R*math.cos(math.pi/6+i*math.pi/3), cy+R*math.sin(math.pi/6+i*math.pi/3)) for i in range(6)]

def square_loop(x0,y0,s,n=16):
    pts=[]
    for k in range(n): pts.append((x0+s*k/n, y0))
    for k in range(n): pts.append((x0+s, y0+s*k/n))
    for k in range(n): pts.append((x0+s-s*k/n, y0+s))
    for k in range(n): pts.append((x0, y0+s-s*k/n))
    return pts

def ang_sorted(loop,c):
    a=[(math.atan2(p[1]-c[1],p[0]-c[0]))%(2*math.pi) for p in loop]
    i0=int(np.argmin(a)); L=loop[i0:]+loop[:i0]; A=a[i0:]+a[:i0]
    U=[A[0]]
    for x in A[1:]:
        while x<U[-1]: x+=2*math.pi
        U.append(x)
    return L,U

def zipper(outer,inner,c):
    """外圈、內圈都是繞 c 的星形；回傳 2D 三角形（含座標），之後再定方向"""
    O,ao=ang_sorted(outer,c); I,ai=ang_sorted(inner,c)
    O=O+[O[0]]; ao=ao+[ao[0]+2*math.pi]; I=I+[I[0]]; ai=ai+[ai[0]+2*math.pi]
    tris=[]; i=j=0
    while i<len(O)-1 or j<len(I)-1:
        if j>=len(I)-1 or (i<len(O)-1 and ao[i+1]<=ai[j+1]):
            tris.append((O[i],O[i+1],I[j])); i+=1
        else:
            tris.append((O[i],I[j],I[j+1])); j+=1
    return tris

def area2(t): (ax,ay),(bx,by),(cx,cy)=t; return (bx-ax)*(cy-ay)-(by-ay)*(cx-ax)

def add_face(m,tris2d,z,up):
    for t in tris2d:
        a=area2(t)
        if abs(a)<1e-12: continue
        t=t if (a>0)==up else (t[0],t[2],t[1])
        m.tri(*[(p[0],p[1],z) for p in t])

def add_walls_from_boundary(m,top_tris2d,z0,z1):
    # 上表面（法向 +z、逆時針）只出現一次的邊＝邊界，往外長牆
    cnt={}
    for t in top_tris2d:
        a=area2(t)
        if abs(a)<1e-12: continue
        if a<0: t=(t[0],t[2],t[1])
        for u,v in ((t[0],t[1]),(t[1],t[2]),(t[2],t[0])):
            ku=tuple(round(c,6) for c in u); kv=tuple(round(c,6) for c in v)
            cnt[(ku,kv)]=cnt.get((ku,kv),0)+1
    for (u,v),n in cnt.items():
        if (v,u) in cnt: continue
        ub,vb,ut,vt=(u[0],u[1],z0),(v[0],v[1],z0),(u[0],u[1],z1),(v[0],v[1],z1)
        m.tri(ub,vb,vt); m.tri(ub,vt,ut)

def prism(m,tris2d,z0,z1):
    add_face(m,tris2d,z1,True); add_face(m,tris2d,z0,False); add_walls_from_boundary(m,tris2d,z0,z1)

def wall_loop(m,loop,z0,z1,outward=True):
    L=loop if outward else loop[::-1]
    # loop 要逆時針才是「外牆」
    s=sum(area2((L[0],L[i],L[i+1])) for i in range(1,len(L)-1))
    if s<0 and outward: L=L[::-1]
    if s>0 and not outward: pass
    n=len(L)
    for i in range(n):
        u,v=L[i],L[(i+1)%n]
        ub,vb,ut,vt=(u[0],u[1],z0),(v[0],v[1],z0),(u[0],u[1],z1),(v[0],v[1],z1)
        m.tri(ub,vb,vt); m.tri(ub,vt,ut)

def boss(m,cx,cy,r_out=4.5,hole=3.4,nut_af=5.7,pocket=5.0,h=8.0):
    c=(cx,cy); O=circle(cx,cy,r_out,48); I=circle(cx,cy,hole/2,48); H=hexagon(cx,cy,nut_af)
    add_face(m,zipper(O,H,c),0.0,False)        # 底面
    add_face(m,zipper(H,I,c),pocket,False)     # 螺帽槽頂（往下）
    add_face(m,zipper(O,I,c),h,True)           # 頂面
    wall_loop(m,O,0.0,h,True)                  # 外牆
    for L,z0,z1 in ((H,0.0,pocket),(I,pocket,h)):  # 內壁：法向朝中心
        Lc=L[:]  # 逆時針
        n=len(Lc)
        for i in range(n):
            u,v=Lc[(i+1)%n],Lc[i]
            ub,vb,ut,vt=(u[0],u[1],z0),(v[0],v[1],z0),(u[0],u[1],z1),(v[0],v[1],z1)
            m.tri(ub,vb,vt); m.tri(ub,vt,ut)

def box(m,x0,y0,x1,y1,z0,z1):
    r=[(x0,y0),(x1,y0),(x1,y1),(x0,y1)]
    prism(m,[(r[0],r[1],r[2]),(r[0],r[2],r[3])],z0,z1)

def write_stl(path,meshes):
    tris=[]
    for m in meshes:
        for a,b,c in m.f: tris.append((m.v[a],m.v[b],m.v[c]))
    with open(path,'wb') as fh:
        fh.write(b'Cross Defuse test coupon'.ljust(80,b' ')); fh.write(struct.pack('<I',len(tris)))
        for a,b,c in tris:
            A,B,C=map(np.array,(a,b,c)); nrm=np.cross(B-A,C-A); l=np.linalg.norm(nrm); nrm=nrm/l if l else nrm
            fh.write(struct.pack('<12fH',*nrm,*a,*b,*c,0))
    return len(tris)

def check(m,name):
    e={}
    for a,b,c in m.f:
        for u,v in ((a,b),(b,c),(c,a)): e[(u,v)]=e.get((u,v),0)+1
    bad=[k for k,n in e.items() if n!=1 or (k[1],k[0]) not in e]
    V=np.array(m.v); vol=0.0
    for a,b,c in m.f: vol+=np.dot(V[a],np.cross(V[b],V[c]))/6
    print(f'{name}: {len(m.f)} 三角形, 非流形邊 {len(bad)}, 體積 {vol:.1f} mm³')
    return len(bad)==0 and vol>0

