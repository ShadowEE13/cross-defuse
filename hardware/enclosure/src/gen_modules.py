"""Cross Defuse 模組化炸彈：① 主面板、② 地圖、④ 同步鎖、⑤ 鑰匙盒、電子托盤（STL＋DXF，單位 mm）。
面板一律「正面朝下」列印：版面先用正面座標（玩家看過去，x 向右、y 往後）寫，
不對稱的面板（①）輸出時左右鏡像，翻過來裝就會是正面的樣子。"""
import math, sys
import os
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import numpy as np
from cdlib import Mesh, zipper, prism, circle, dhole, check, write_stl
from gen_parts import Boxes, DXF

PANEL_T = 3.0
HOLE_M3 = 3.4       # M3 穿孔
TAP_M3 = 3.2        # M3 攻牙
TAP_M2 = 2.0        # M2 攻牙
TAP_M25 = 2.2       # M2.5 攻牙
RIB_H = 6.0         # 面板背面補強肋高度

def rect_hole(cx, cy, w, h, n=8):
    x0, x1, y0, y1 = cx - w / 2, cx + w / 2, cy - h / 2, cy + h / 2
    p = []
    for k in range(n): p.append((x0 + (x1 - x0) * k / n, y0))
    for k in range(n): p.append((x1, y0 + (y1 - y0) * k / n))
    for k in range(n): p.append((x1 - (x1 - x0) * k / n, y1))
    for k in range(n): p.append((x0, y1 - (y1 - y0) * k / n))
    return p

# ---------- 形狀描述（同一份資料給 STL 和 DXF 用）----------
def C(cx, cy, d): return ('c', cx, cy, d)
def R(cx, cy, w, h): return ('r', cx, cy, w, h)
def D(cx, cy, d, flat): return ('d', cx, cy, d, flat)

def shape_pts(s):
    if s[0] == 'c': return circle(s[1], s[2], s[3] / 2, 96 if s[3] > 10 else 48)
    if s[0] == 'r': return rect_hole(*s[1:])
    if s[0] == 'd': return dhole(s[1], s[2], s[3] / 2, s[4])

def mirror_shape(s, W):
    return (s[0], W - s[1]) + tuple(s[2:])

def plate_rows(W, rows, z0, z1, step=4.0):
    """rows = [(y0, y1, xcuts, {欄: 形狀})]；每格最多一個孔。
    所有格子的邊都用同一組全域分割點取樣，上下列的接縫頂點才會一致。"""
    gx = set(np.round(np.arange(0, W + 1e-9, step), 4))
    gy = set()
    H = rows[-1][1]
    for y0, y1, cuts, _ in rows:
        gx.update(round(c, 4) for c in cuts); gy.update((round(y0, 4), round(y1, 4)))
    gy.update(np.round(np.arange(0, H + 1e-9, step), 4))
    gx = sorted(gx); gy = sorted(gy)
    top = []
    for y0, y1, cuts, holes in rows:
        for i in range(len(cuts) - 1):
            x0, x1 = cuts[i], cuts[i + 1]
            loop = [(x, y0) for x in gx if x0 - 1e-6 <= x < x1 - 1e-6]
            loop += [(x1, y) for y in gy if y0 - 1e-6 <= y < y1 - 1e-6]
            loop += [(x, y1) for x in reversed(gx) if x0 + 1e-6 < x <= x1 + 1e-6]
            loop += [(x0, y) for y in reversed(gy) if y0 + 1e-6 < y <= y1 + 1e-6]
            if i in holes:
                s = holes[i]; top += zipper(loop, shape_pts(s), (s[1], s[2]))
            else:
                c = ((x0 + x1) / 2, (y0 + y1) / 2)
                top += [(loop[k], loop[(k + 1) % len(loop)], c) for k in range(len(loop))]
    m = Mesh(); prism(m, top, z0, z1); return m

def post(cx, cy, od, hole, z0, z1):
    m = Mesh(); c = (cx, cy)
    prism(m, zipper(circle(cx, cy, od / 2, 48), circle(cx, cy, hole / 2, 32), c), z0, z1)
    return m

def transform(meshes, fn):
    """把網格的每個點經過 fn 轉換；鏡像（行列式 < 0）時把三角形反向"""
    out = []
    a = np.array(fn((0, 0, 0))); J = np.array([np.array(fn(e)) - a for e in ((1, 0, 0), (0, 1, 0), (0, 0, 1))]).T
    flip = np.linalg.det(J) < 0
    for m in meshes:
        n = Mesh()
        for f in m.f:
            p = [fn(m.v[i]) for i in f]
            if flip: p = [p[0], p[2], p[1]]
            n.tri(*p)
        out.append(n)
    return out

def panel(W, rows, posts, ribs=True, mirror=False):
    """回傳 (網格, DXF 形狀表)。posts = [(cx, cy, od, hole, h)]，長在面板背面"""
    if mirror:
        rows = [(y0, y1, sorted(W - c for c in cuts),
                 {len(cuts) - 2 - i: mirror_shape(s, W) for i, s in holes.items()}) for y0, y1, cuts, holes in rows]
        posts = [(W - x, y, od, hl, h) for x, y, od, hl, h in posts]
    H = rows[-1][1]
    meshes = [plate_rows(W, rows, 0, PANEL_T)]
    for x, y, od, hl, h in posts: meshes.append(post(x, y, od, hl, PANEL_T - 0.5, PANEL_T + h))
    rb = Boxes()
    if ribs:
        z0, z1 = PANEL_T - 1, PANEL_T + RIB_H
        rb.add(0, 0, W, 3, z0, z1); rb.add(0, H - 3, W, H, z0, z1); rb.add(0, 0, 3, H, z0, z1); rb.add(W - 3, 0, W, H, z0, z1)
    meshes += list(rb)
    shapes = [s for r in rows for s in r[3].values()]
    return meshes, dict(W=W, H=H, shapes=shapes, posts=posts, ribs=ribs)

def panel_dxf(info, path):
    d = DXF(); W, H = info['W'], info['H']
    d.rect('PLATE', 0, 0, W, H)
    for s in info['shapes']:
        if s[0] == 'c': d.circle('PLATE', (s[1], s[2]), s[3] / 2)
        elif s[0] == 'r': d.rect('PLATE', s[1] - s[3] / 2, s[2] - s[4] / 2, s[1] + s[3] / 2, s[2] + s[4] / 2)
        else: d.dhole('PLATE', (s[1], s[2]), s[3], s[4])
    for x, y, od, hl, h in info['posts']:
        d.circle('POST', (x, y), od / 2); d.circle('POST', (x, y), hl / 2)
    if info['ribs']: d.rect('RIB', 3, 3, W - 3, H - 3)
    d.save(path)

# ======================================================================
# ① 主面板 160×140（正面座標）
#   上排：TM1637＋失誤燈 ×3；中排：LCD＋鑰匙開關；下排：拔線（迷你麵包板貼在正面）＋蜂鳴器
#   四角銅柱孔間距 120×120，銅柱 80（40＋40）
# ======================================================================
def main_panel():
    W = 160
    rows = [
        (0, 20, [0, 40, 120, 160], {0: C(20, 10, HOLE_M3), 2: C(140, 10, HOLE_M3)}),
        (20, 45, [0, 120, 160], {1: C(130, 30, 5.0)}),                       # 蜂鳴器出音孔
        (45, 66, [0, 75, 160], {0: R(45, 57, 30, 6)}),                        # 拔線的穿線槽
        (66, 104, [0, 110, 160], {0: R(60.2, 84.65, 71.8, 24.9),              # LCD 黑框方孔
                                  1: D(138, 85, 22.5, 22.0)}),               # 鑰匙開關
        (104, 140, [0, 27, 70, 106, 118, 131, 160], {
            0: C(20, 130, HOLE_M3), 1: R(46.75, 119.8, 30.7, 14.6),          # TM1637 顯示區
            2: C(100, 121, 5.2), 3: C(112, 121, 5.2), 4: C(124, 121, 5.2),   # 失誤燈
            5: C(140, 130, HOLE_M3)}),
    ]
    posts = []
    for x, y in ((22.45, 69.55), (97.45, 69.55), (22.45, 100.55), (97.45, 100.55)):
        posts.append((x, y, 6.0, TAP_M3, 4.0))                                # LCD：M3×8 自攻
    for x, y in ((26.8, 111.75), (63.9, 111.75), (26.8, 129.95), (63.9, 129.95)):
        posts.append((x, y, 5.0, TAP_M2, 4.6))                                # TM1637：M2
    posts.append((130, 30, 15.5, 12.3, 4.0))                                  # 蜂鳴器圓環座
    return panel(W, rows, posts, mirror=True)

# ======================================================================
# ② 地圖 140×200：方向鈕十字（中心 70,65、中心距 40），點矩陣在上（中心 70,154）
#   6 根銅柱 70（40＋30）在十字斜角和上方；點矩陣用兩根柱＋托架（連接片）撐住
# ======================================================================
def map_panel():
    W = 140
    rows = [
        (0, 45, [0, 50, 90, 140], {0: C(30, 25, HOLE_M3), 1: C(70, 25, 28.0), 2: C(110, 25, HOLE_M3)}),
        (45, 85, [0, 50, 90, 140], {0: C(30, 65, 28.0), 2: C(110, 65, 28.0)}),
        (85, 125, [0, 50, 90, 140], {0: C(30, 105, HOLE_M3), 1: C(70, 105, 28.0), 2: C(110, 105, HOLE_M3)}),
        (125, 176, [0, 50, 90, 140], {1: R(70, 154, 32.6, 32.6)}),
        (176, 200, [0, 50, 90, 140], {0: C(30, 185, HOLE_M3), 2: C(110, 185, HOLE_M3)}),
    ]
    posts = [(70, 134, 6.0, TAP_M3, 10.3), (70, 174, 6.0, TAP_M3, 10.3)]     # 點矩陣托架柱
    return panel(W, rows, posts, mirror=True)

# ======================================================================
# ④ 同步鎖 80×100：SG90 轉軸（40,62），刻度半徑 25 在上；旋鈕（40,30）在下
#   4 根銅柱 45（25＋20），間距 40×80
# ======================================================================
def sync_panel():
    W = 80
    rows = [
        (0, 22, [0, 30, 50, 80], {0: C(20, 12, HOLE_M3), 2: C(60, 12, HOLE_M3)}),
        (22, 46, [0, 30, 50, 80], {1: C(40, 30, 7.4)}),                       # 旋鈕 M7
        (46, 80, [0, 30, 50, 80], {1: C(40, 62, 13.0)}),                      # SG90 轉軸
        (80, 100, [0, 30, 50, 80], {0: C(20, 92, HOLE_M3), 2: C(60, 92, HOLE_M3)}),
    ]
    posts = [(30.03, 62, 6.0, TAP_M2, 4.4), (58.17, 62, 6.0, TAP_M2, 4.4)]   # SG90 耳片
    return panel(W, rows, posts, mirror=True)

def pointer():
    """SG90 延長指針 30×4×1.6，用瞬間膠黏在單臂舵臂上"""
    m = Mesh(); from cdlib import box; box(m, 0, 0, 30, 4, 0, 1.6); return [m]

# ======================================================================
# 電子托盤 112×118：Pi 4 在前、Mega 在後（兩者 USB 都在右邊），直接鎖在底板上
# ======================================================================
def tray():
    W = 112
    rows = [(0, 59, [0, 56, 112], {0: C(36, 39, HOLE_M3), 1: C(76, 39, HOLE_M3)}),
            (59, 118, [0, 56, 112], {0: C(36, 79, HOLE_M3), 1: C(76, 79, HOLE_M3)})]
    posts = []
    for x, y in ((17, 3.5), (75, 3.5), (17, 52.5), (75, 52.5)): posts.append((x, y, 6.0, TAP_M25, 10))      # Pi 4
    for x, y in ((92.83, 112.76), (91.56, 64.5), (40.76, 107.68), (16.63, 64.5)): posts.append((x, y, 6.0, 2.8, 10))  # Mega（轉 180°）
    meshes = [plate_rows(W, rows, 0, PANEL_T)]
    for x, y, od, hl, h in posts: meshes.append(post(x, y, od, hl, PANEL_T - 0.5, PANEL_T + h))
    shapes = [s for r in rows for s in r[3].values()]
    return meshes, dict(W=W, H=118, shapes=shapes, posts=posts, ribs=False)

# ======================================================================
# ⑤ 鑰匙盒 65×60×44＋上蓋（鉸鏈在左，M3 當軸）；MG90S 在右邊的座上，單臂舵臂卡住上蓋的勾子
# ======================================================================
SERVO = dict(body=(12.1, 23.2), ear_dy=14.775, ear_top=25.0)  # MG90S 實測：本體同 SG90、耳片孔距 29.55、耳片底到轉軸頂 11.8
def key_box():
    meshes = []
    # 底板：2 個 M3 孔（間距 40）＋伺服馬達穿線孔
    rows = [(0, 20, [0, 32, 65], {0: C(12.5, 10, HOLE_M3), 1: C(52.5, 10, HOLE_M3)}),
            (20, 60, [0, 32, 65], {1: R(50, 34.1, 16.5, 24.0)})]
    meshes.append(plate_rows(65, rows, 0, 3))
    b = Boxes()
    b.add(0, 0, 3, 60, 0, 44); b.add(62, 0, 65, 60, 0, 44); b.add(0, 0, 65, 3, 0, 44); b.add(0, 57, 65, 60, 0, 44)
    # 伺服馬達座（x 38–62，高 25）：中間是馬達本體的洞，前後兩塊各有一個耳片攻牙孔
    b.add(38, 22.1, 41.75, 46.1, 0, 25); b.add(58.25, 22.1, 62, 46.1, 0, 25)
    meshes += list(b)
    front = plate_rows(24, [(0, 19.1, [0, 24], {0: C(12, 34.1 - SERVO['ear_dy'] - 3, TAP_M2)})], 0, 25)
    back = plate_rows(24, [(0, 10.9, [0, 24], {0: C(12, 34.1 + SERVO['ear_dy'] - 46.1, TAP_M2)})], 0, 25)
    meshes += transform([front], lambda p: (p[0] + 38, p[1] + 3, p[2]))
    meshes += transform([back], lambda p: (p[0] + 38, p[1] + 46.1, p[2]))
    # 左牆外的鉸鏈耳（xz 平面的板，厚 3 沿 y），孔在 (x=-5, z=40)
    ear = plate_rows(10, [(0, 30, [0, 10], {}), (30, 44, [0, 10], {0: C(4, 40, HOLE_M3)})], 0, 3)
    for y0 in (9.5, 47.5):
        meshes += transform([ear], lambda p, y0=y0: (p[0] - 9, p[2] + y0, p[1]))
    return meshes

def lid_assembled():
    meshes = []
    rows = [(0, 20, [0, 66], {}), (20, 40, [0, 30, 42, 66], {1: R(36, 26, 3.4, 6.4)}), (40, 65, [0, 66], {})]
    meshes += transform([plate_rows(66, rows, 0, 3)], lambda p: (p[0] - 1, p[1] - 5, p[2] + 44))
    ear = plate_rows(9, [(0, 11, [0, 9], {0: C(4, 4, HOLE_M3)})], 0, 3)
    for y0 in (6.0, 51.0):
        meshes += transform([ear], lambda p, y0=y0: (p[0] - 9, p[2] + y0, p[1] + 36))
    return meshes

def lid_print():
    """上蓋翻面列印：蓋子頂面貼平台，鉸鏈耳朝上"""
    return transform(lid_assembled(), lambda p: (p[0] + 1, 60 - p[1], 47 - p[2]))

def hook():
    """門勾（平放列印）：C 字形，凸榫插進上蓋的槽、點瞬間膠"""
    b = Boxes()
    b.add(0, 0, 8, 16, 0, 3); b.add(8, 0, 20, 4, 0, 3); b.add(1, 16, 7, 19, 0, 3)
    return list(b)

def hook_assembled():
    return transform(hook(), lambda p: (33.5 + p[2], 17 + p[0], 28 + p[1]))

# ======================================================================
if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, '..', 'models')
    import os; os.makedirs(out, exist_ok=True)
    parts = {}
    for name, fn in (('panel-1-main', main_panel), ('panel-2-map', map_panel), ('panel-4-sync', sync_panel), ('tray', tray)):
        meshes, info = fn(); parts[name] = meshes; panel_dxf(info, f'{out}/{name}.dxf')
    parts['pointer-4'] = pointer()
    parts['box-5'] = key_box()
    parts['lid-5'] = lid_print()
    parts['hook-5'] = hook()
    allok = True
    for name, meshes in parts.items():
        ok = all(check(m, f'{name}#{i}') for i, m in enumerate(meshes)); allok &= ok
        n = write_stl(f'{out}/{name}.stl', meshes)
        V = sum(abs(np.sum([np.dot(np.array(m.v[a]), np.cross(np.array(m.v[b]), np.array(m.v[c]))) / 6 for a, b, c in m.f])) for m in meshes)
        print(f'== {name}: {n} 三角形, {"封閉" if ok else "有問題"}, 實體約 {V/1000:.1f} cm³')
    # 組裝檢查用
    write_stl(f'{out}/check-5-assembled.stl', key_box() + lid_assembled() + hook_assembled())
    print('ALL OK' if allok else 'SOME BAD')
