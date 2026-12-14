"""測試片的 2D 圖（DXF R12，單位 mm），給 Onshape 匯入草圖用。
圖層：PLATE（面板片，拉伸 3）、GRID（格子片外形，拉伸 8）、POCKET（六角螺帽槽，從底面切 5）"""
import math, sys
out=[]
def g(code,val): out.append(f"{code}\n{val}")
def line(layer,x1,y1,x2,y2):
    g(0,'LINE');g(8,layer);g(10,f'{x1:.4f}');g(20,f'{y1:.4f}');g(30,0);g(11,f'{x2:.4f}');g(21,f'{y2:.4f}');g(31,0)
def circle(layer,x,y,r):
    g(0,'CIRCLE');g(8,layer);g(10,f'{x:.4f}');g(20,f'{y:.4f}');g(30,0);g(40,f'{r:.4f}')
def arc(layer,x,y,r,a0,a1):
    g(0,'ARC');g(8,layer);g(10,f'{x:.4f}');g(20,f'{y:.4f}');g(30,0);g(40,f'{r:.4f}');g(50,f'{a0:.4f}');g(51,f'{a1:.4f}')
def rect(layer,x0,y0,x1,y1):
    line(layer,x0,y0,x1,y0);line(layer,x1,y0,x1,y1);line(layer,x1,y1,x0,y1);line(layer,x0,y1,x0,y0)
def dhole(layer,cx,cy,d,flat):
    r=d/2;h=flat/2;x=math.sqrt(r*r-h*h);t=math.degrees(math.atan2(h,x))
    arc(layer,cx,cy,r,-t,t); arc(layer,cx,cy,r,180-t,180+t)
    line(layer,cx-x,cy+h,cx+x,cy+h); line(layer,cx-x,cy-h,cx+x,cy-h)
g(0,'SECTION');g(2,'HEADER');g(9,'$ACADVER');g(1,'AC1009');g(9,'$INSUNITS');g(70,4);g(0,'ENDSEC')
g(0,'SECTION');g(2,'ENTITIES')
# 面板片 160×80，8 個孔
rect('PLATE',0,0,160,80)
circle('PLATE',20,60,28.0/2)            # 5111
dhole('PLATE',60,60,22.5,20.4)          # 大按鈕（上下切平）
circle('PLATE',100,60,16.4/2)           # 鑰匙開關（未實測）
circle('PLATE',140,60,7.4/2)            # 旋鈕
circle('PLATE',20,20,5.0/2); circle('PLATE',60,20,5.3/2)   # LED
circle('PLATE',100,20,3.4/2); circle('PLATE',140,20,3.2/2) # M3
# 格子片：孔座 ø9（孔 ø3.4）＋四支肋條 3 寬、到中心 20
gx,gy=200,40
circle('GRID',gx,gy,4.5); circle('GRID',gx,gy,1.7)
rect('GRID',gx+4,gy-1.5,gx+20,gy+1.5); rect('GRID',gx-20,gy-1.5,gx-4,gy+1.5)
rect('GRID',gx-1.5,gy+4,gx+1.5,gy+20); rect('GRID',gx-1.5,gy-20,gx+1.5,gy-4)
# 六角螺帽槽：對邊 5.7（頂點朝 ±30°）
R=5.7/math.sqrt(3); P=[(gx+R*math.cos(math.radians(30+60*i)),gy+R*math.sin(math.radians(30+60*i))) for i in range(6)]
for i in range(6): line('POCKET',*P[i],*P[(i+1)%6])
g(0,'ENDSEC');g(0,'EOF')
open(sys.argv[1] if len(sys.argv)>1 else 'test-coupon.dxf','w').write('\n'.join(out)+'\n')
