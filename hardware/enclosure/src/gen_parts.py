"""Cross Defuse 模組化炸彈：底板格子塊、連接片、③ 按鈕面板（STL＋DXF，單位 mm）。
測試片（12/03）修正：六角螺帽槽 5.7→5.9、LED 孔 5.2、M3 穿孔 3.4。"""
import math, sys
import os
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cdlib import Mesh, zipper, prism, boss, box, circle, dhole, check, write_stl

GRID = 40.0          # 格點間距
RIB_W, RIB_H = 3.0, 8.0
BOSS_R, HOLE, NUT_AF, POCKET = 5.0, 3.4, 5.9, 5.0
PANEL_T = 3.0
LED_D = 5.2          # 5 mm LED（失誤燈、摩斯 LED）
RGB_D = 10.3         # ③ 的 RGB 是 10 mm LED：本體 9.9、凸緣 10.6（12/08 實測），凸緣卡在背面

class Boxes(list):
    """每個方塊各自一個封閉網格（相碰的方塊不共用頂點）"""
    def add(self, *a):
        m = Mesh(); box(m, *a); self.append(m)

def rect_loop(x0, y0, x1, y1, n=12):
    p = []
    for k in range(n): p.append((x0 + (x1 - x0) * k / n, y0))
    for k in range(n): p.append((x1, y0 + (y1 - y0) * k / n))
    for k in range(n): p.append((x1 - (x1 - x0) * k / n, y1))
    for k in range(n): p.append((x0, y1 - (y1 - y0) * k / n))
    return p

def plate_with_holes(xcuts, ycuts, holes, z0, z1):
    """xcuts/ycuts 把板子切成格子；holes={(i,j): (中心, 孔的點列)}，每格最多一個孔"""
    m = Mesh(); top = []
    for i in range(len(xcuts) - 1):
        for j in range(len(ycuts) - 1):
            x0, x1, y0, y1 = xcuts[i], xcuts[i + 1], ycuts[j], ycuts[j + 1]
            loop = rect_loop(x0, y0, x1, y1)
            if (i, j) in holes:
                c, pts = holes[(i, j)]
                top += zipper(loop, pts, c)
            else:
                c = ((x0 + x1) / 2, (y0 + y1) / 2)
                top += [(loop[k], loop[(k + 1) % len(loop)], c) for k in range(len(loop))]
    prism(m, top, z0, z1)
    return m

# ---------- 底板格子塊 200×120 ----------
def base_tile():
    W, H = 200.0, 120.0
    xs = [20 + GRID * k for k in range(5)]   # 20 60 100 140 180
    ys = [20 + GRID * k for k in range(3)]   # 20 60 100
    bosses = Mesh(); ribs = Boxes()
    for x in xs:
        for y in ys: boss(bosses, x, y, r_out=BOSS_R, hole=HOLE, nut_af=NUT_AF, pocket=POCKET, h=RIB_H)
    h = RIB_W / 2; g = BOSS_R - 0.5
    # 外框
    ribs.add(0, 0, W, RIB_W, 0, RIB_H); ribs.add(0, H - RIB_W, W, H, 0, RIB_H)
    ribs.add(0, 0, RIB_W, H, 0, RIB_H); ribs.add(W - RIB_W, 0, W, H, 0, RIB_H)
    # 直肋：在孔座處斷開
    for x in xs:
        stops = [1.0] + [v for y in ys for v in (y - g, y + g)] + [H - 1.0]
        for a, b in zip(stops[0::2], stops[1::2]): ribs.add(x - h, a, x + h, b, 0, RIB_H)
    for y in ys:
        stops = [1.0] + [v for x in xs for v in (x - g, x + g)] + [W - 1.0]
        for a, b in zip(stops[0::2], stops[1::2]): ribs.add(a, y - h, b, y + h, 0, RIB_H)
    return [bosses] + list(ribs), (xs, ys, W, H)

# ---------- 連接片 60×10×3（跨接縫的兩個孔座，孔距 40）----------
def joiner():
    xc = [0, 20, 40, 60]; yc = [0, 10]
    holes = {(0, 0): ((10, 5), circle(10, 5, HOLE / 2, 40)), (2, 0): ((50, 5), circle(50, 5, HOLE / 2, 40))}
    return [plate_with_holes(xc, yc, holes, 0, PANEL_T)]

# ---------- ③ 按鈕面板 100×100 ----------
BTN = (50.0, 45.0); LED = (50.0, 74.0)
CORNERS = [(10, 10), (90, 10), (10, 90), (90, 90)]   # 銅柱孔，間距 80
def button_panel():
    xc = [0, 20, 80, 100]; yc = [0, 20, 62, 86, 100]
    holes = {
        (0, 0): ((10, 10), circle(10, 10, HOLE / 2, 40)), (2, 0): ((90, 10), circle(90, 10, HOLE / 2, 40)),
        (0, 3): ((10, 90), circle(10, 90, HOLE / 2, 40)), (2, 3): ((90, 90), circle(90, 90, HOLE / 2, 40)),
        (1, 1): (BTN, dhole(*BTN, 22.5, 20.4)),        # 大按鈕：ø22.5、前後切平 20.4
        (1, 2): (LED, circle(*LED, RGB_D / 2, 64)),     # RGB LED ø10.3（10 mm LED，凸緣卡住）
    }
    plate = plate_with_holes(xc, yc, holes, 0, PANEL_T)
    ribs = Boxes()   # 背面補強（列印時正面朝下貼平台，肋條朝上）
    ribs.add(0, 0, 100, 3, 2, 9); ribs.add(0, 97, 100, 100, 2, 9)
    ribs.add(0, 0, 3, 100, 2, 9); ribs.add(97, 0, 100, 100, 2, 9)
    ribs.add(20.5, 0, 23.5, 100, 2, 9); ribs.add(76.5, 0, 79.5, 100, 2, 9)
    return [plate] + list(ribs)

# ---------- DXF ----------
class DXF:
    def __init__(s): s.o = []
    def g(s, c, v): s.o.append(f"{c}\n{v}")
    def line(s, L, a, b): s.g(0,'LINE');s.g(8,L);s.g(10,f'{a[0]:.4f}');s.g(20,f'{a[1]:.4f}');s.g(30,0);s.g(11,f'{b[0]:.4f}');s.g(21,f'{b[1]:.4f}');s.g(31,0)
    def circle(s, L, c, r): s.g(0,'CIRCLE');s.g(8,L);s.g(10,f'{c[0]:.4f}');s.g(20,f'{c[1]:.4f}');s.g(30,0);s.g(40,f'{r:.4f}')
    def arc(s, L, c, r, a0, a1): s.g(0,'ARC');s.g(8,L);s.g(10,f'{c[0]:.4f}');s.g(20,f'{c[1]:.4f}');s.g(30,0);s.g(40,f'{r:.4f}');s.g(50,f'{a0:.4f}');s.g(51,f'{a1:.4f}')
    def rect(s, L, x0, y0, x1, y1):
        P = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        for i in range(4): s.line(L, P[i], P[(i + 1) % 4])
    def dhole(s, L, c, d, flat):
        r = d / 2; h = flat / 2; x = math.sqrt(r * r - h * h); t = math.degrees(math.atan2(h, x))
        s.arc(L, c, r, -t, t); s.arc(L, c, r, 180 - t, 180 + t)
        s.line(L, (c[0] - x, c[1] + h), (c[0] + x, c[1] + h)); s.line(L, (c[0] - x, c[1] - h), (c[0] + x, c[1] - h))
    def hexagon(s, L, c, af):
        R = af / math.sqrt(3); P = [(c[0] + R * math.cos(math.radians(30 + 60 * i)), c[1] + R * math.sin(math.radians(30 + 60 * i))) for i in range(6)]
        for i in range(6): s.line(L, P[i], P[(i + 1) % 6])
    def save(s, path):
        head = ['0','SECTION','2','HEADER','9','$ACADVER','1','AC1009','9','$INSUNITS','70','4','0','ENDSEC','0','SECTION','2','ENTITIES']
        open(path, 'w').write('\n'.join(head) + '\n' + '\n'.join(s.o) + '\n0\nENDSEC\n0\nEOF\n')

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'models')
    tile, (xs, ys, W, H) = base_tile()
    for name, meshes in (('base-tile', tile), ('joiner', joiner()), ('panel-3-button', button_panel())):
        ok = all(check(m, f'{name}#{i}') for i, m in enumerate(meshes))
        n = write_stl(f'{out}/{name}.stl', meshes); print(name, n, '三角形', '封閉' if ok else '有問題')
    # DXF：底板（RIB 肋條、BOSS 孔座、POCKET 螺帽槽）
    d = DXF(); d.rect('RIB', 0, 0, W, H); d.rect('RIB', RIB_W, RIB_W, W - RIB_W, H - RIB_W)
    for x in xs: d.rect('RIB', x - 1.5, 0, x + 1.5, H)
    for y in ys: d.rect('RIB', 0, y - 1.5, W, y + 1.5)
    for x in xs:
        for y in ys: d.circle('BOSS', (x, y), BOSS_R); d.circle('BOSS', (x, y), HOLE / 2); d.hexagon('POCKET', (x, y), NUT_AF)
    d.save(f'{out}/base-tile.dxf')
    d = DXF(); d.rect('PLATE', 0, 0, 60, 10); d.circle('PLATE', (10, 5), HOLE / 2); d.circle('PLATE', (50, 5), HOLE / 2); d.save(f'{out}/joiner.dxf')
    d = DXF(); d.rect('PLATE', 0, 0, 100, 100)
    for c in CORNERS: d.circle('PLATE', c, HOLE / 2)
    d.dhole('PLATE', BTN, 22.5, 20.4); d.circle('PLATE', LED, RGB_D / 2)
    for r in ((0, 0, 100, 3), (0, 97, 100, 100), (0, 0, 3, 100), (97, 0, 100, 100), (20.5, 0, 23.5, 100), (76.5, 0, 79.5, 100)): d.rect('RIB', *r)
    d.save(f'{out}/panel-3-button.dxf')
