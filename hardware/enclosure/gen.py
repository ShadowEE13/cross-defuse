"""炸彈盒面板與盒內配置圖（1:1，單位 mm）。

產生：
  panel-layout.svg     上蓋面板：紅線＝要切的孔，灰虛線＝模組外框／面板下的零件，黑字＝標示
  interior-layout.svg  盒內底板配置（俯視）
所有座標以面板左上角為原點，y 往下；面板下緣＝實體玩家那一側。
"""
from pathlib import Path

OUT = Path(__file__).parent
W, H = 280, 180          # 面板＝盒子外尺寸（長×寬）
BOX_H = 95               # 盒子外高
T = 3                    # 板厚

CUT = 'stroke="#d00000" stroke-width="0.25" fill="none"'
REF = 'stroke="#808080" stroke-width="0.25" stroke-dasharray="1.5,1" fill="none"'
FONT = "font-family=\"Noto Sans CJK TC, Noto Sans TC, Microsoft JhengHei, sans-serif\""


def text(x, y, s, size=3.2, anchor="middle", color="#000", weight="normal"):
    return (f'<text x="{x:.2f}" y="{y:.2f}" font-size="{size}" text-anchor="{anchor}" '
            f'fill="{color}" font-weight="{weight}" {FONT}>{s}</text>')


def rect_c(cx, cy, w, h, style=CUT, rx=0):
    return f'<rect x="{cx - w / 2:.2f}" y="{cy - h / 2:.2f}" width="{w:.2f}" height="{h:.2f}" rx="{rx}" {style}/>'


def circle(cx, cy, d, style=CUT):
    return f'<circle cx="{cx:.2f}" cy="{cy:.2f}" r="{d / 2:.2f}" {style}/>'


def dim_note(cx, cy, s, dy=0):
    return text(cx, cy + dy, s, size=2.4, color="#d00000")


def page(title, sub, body):
    """A4 橫向一頁：上方標題、比例尺，圖 1:1 放在中間。"""
    ox, oy = (297 - W) / 2, 22
    g = [f'<g transform="translate({ox:.2f},{oy:.2f})">'] + body + ['</g>']
    head = [text(ox, 10, title, size=5, anchor="start", weight="bold"),
            text(ox, 16, sub, size=3, anchor="start", color="#555"),
            f'<line x1="{297 - ox - 100:.2f}" y1="14" x2="{297 - ox:.2f}" y2="14" stroke="#000" stroke-width="0.5"/>',
            f'<line x1="{297 - ox - 100:.2f}" y1="12" x2="{297 - ox - 100:.2f}" y2="16" stroke="#000" stroke-width="0.5"/>',
            f'<line x1="{297 - ox:.2f}" y1="12" x2="{297 - ox:.2f}" y2="16" stroke="#000" stroke-width="0.5"/>',
            text(297 - ox - 50, 11, "比例尺 100 mm（印出來量這條，要剛好 10 cm）", size=2.6)]
    return svg(297, 210, head + g, title)


def svg(width, height, body, title):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}mm" height="{height}mm" '
            f'viewBox="0 0 {width} {height}">\n<title>{title}</title>\n'
            f'<rect x="0" y="0" width="{width}" height="{height}" fill="#ffffff"/>\n'
            + "\n".join(body) + "\n</svg>\n")


# ---------------- 面板 ----------------
P = {
    "matrix": (52, 38),
    "dpad": (52, 112),
    "tm1637": (140, 27),
    "strikes": (174, 27),     # 失誤燈 3 顆，直排在倒數右邊
    "button": (140, 88),
    "lightbar": (140, 130),
    "wires": (140, 158),
    "lcd": (228, 30),
    "morse_led": (199, 82),
    "morse_pot": (226, 82),
    "morse_btn": (255, 82),
    "sync_pot": (204, 148),
    "dial": (246, 148),
    "buzzer": (100, 162),
}


def panel():
    b = []
    # 外框（切割）與四角螺絲孔
    b.append(f'<rect x="0" y="0" width="{W}" height="{H}" rx="3" {CUT}/>')
    for x, y in [(6, 6), (W - 6, 6), (6, H - 6), (W - 6, H - 6)]:
        b.append(circle(x, y, 3.2))
    b.append(text(W - 12, H - 4, "↓ 實體玩家這一側", size=2.6, anchor="end", color="#555"))

    # 點矩陣
    x, y = P["matrix"]
    b.append(rect_c(x, y, 50, 32, REF))
    b.append(rect_c(x, y, 33, 33))
    b.append(text(x, y - 21, "地圖（8×8 點矩陣）", weight="bold"))
    b.append(dim_note(x, y + 21.5, "方孔 33×33；虛線＝PCB 50×32"))

    # 方向鍵
    cx, cy = P["dpad"]
    for dx, dy, lab in [(0, -28, "上"), (0, 28, "下"), (-28, 0, "左"), (28, 0, "右")]:
        b.append(circle(cx + dx, cy + dy, 24))
        b.append(circle(cx + dx, cy + dy, 30, REF))
        b.append(text(cx + dx, cy + dy + 1.2, lab, size=3.4, color="#555"))
    b.append(text(cx, cy + 1.2, "平台", size=3.4, weight="bold"))
    b.append(dim_note(cx, cy + 46, "24 mm 街機按鈕 ×4（圓孔 ø24）"))

    # 倒數
    x, y = P["tm1637"]
    b.append(rect_c(x, y, 42, 24, REF))
    b.append(rect_c(x, y, 31, 15))
    for hx in (-19, 19):
        for hy in (-10.15, 10.15):
            b.append(circle(x + hx, y + hy, 2.2))
    b.append(text(x, y - 14.5, "倒數", weight="bold"))
    b.append(dim_note(x, y + 15.5, "方孔 31×15；M2 孔距 38×20.3"))

    # 失誤燈
    x, y = P["strikes"]
    for k in (-8, 0, 8):
        b.append(circle(x, y + k, 5))
    b.append(text(x, y - 14.5, "失誤", weight="bold"))
    b.append(dim_note(x, y + 15.5, "LED ø5 ×3"))

    # 大按鈕＋燈條
    x, y = P["button"]
    b.append(circle(x, y, 60, REF))
    b.append(circle(x, y, 24))
    b.append(text(x, y - 33, "按鈕模組", weight="bold"))
    b.append(dim_note(x, y + 2, "60 mm 圓頂按鈕"))
    b.append(dim_note(x, y + 5.2, "圓孔 ø24（買到後量）"))
    x, y = P["lightbar"]
    b.append(rect_c(x, y, 60, 8, rx=2))
    b.append(dim_note(x, y + 7.5, "燈條槽 60×8（下墊霧面壓克力＋RGB LED）"))

    # 拔線區
    x, y = P["wires"]
    b.append(rect_c(x, y, 40, 12, rx=1.5))
    for i in range(5):
        px = x - 10.16 + i * 5.08
        b.append(f'<line x1="{px:.2f}" y1="{y - 3:.2f}" x2="{px:.2f}" y2="{y + 3:.2f}" stroke="#808080" stroke-width="0.25"/>')
        b.append(text(px, y - 7.5, str(i + 1), size=3))
    b.append(text(x, y + 13.5, "拔線區（排母 1×5 ×2 從下方對齊槽口）", size=2.6))

    # 蜂鳴器出音孔
    x, y = P["buzzer"]
    b.append(circle(x, y, 2))
    for k in range(6):
        import math
        a = math.radians(60 * k)
        b.append(circle(x + 4 * math.cos(a), y + 4 * math.sin(a), 2))
    b.append(dim_note(x, y + 8.5, "蜂鳴器 ø2 ×7"))

    # LCD
    x, y = P["lcd"]
    b.append(rect_c(x, y + 1.5, 80, 36, REF))
    b.append(rect_c(x, y, 72, 25))
    for hx in (-37.5, 37.5):
        for hy in (-15.5, 15.5):
            b.append(circle(x + hx, y + 1.5 + hy, 3.2, REF))
    b.append(dim_note(x, y + 23.5, "方孔 72×25（照實物金屬框量）；虛線＝PCB 80×36、M3 孔"))

    # 摩斯碼
    lx, ly = P["morse_led"]
    px, py = P["morse_pot"]
    bx, by = P["morse_btn"]
    b.append(text(px, ly - 17, "摩斯碼", weight="bold"))
    b.append(circle(lx, ly, 5))
    b.append(text(lx, ly + 7, "LED ø5", size=2.4, color="#d00000"))
    b.append(circle(px, py, 7))
    b.append(circle(px, py, 20, REF))
    b.append(text(px, py + 14, "頻率旋鈕 ø7", size=2.4, color="#d00000"))
    b.append(circle(bx, by, 24))
    b.append(text(bx, by + 1.2, "送出", size=3.2, color="#555"))
    b.append(text(bx, by + 16, "ø24", size=2.4, color="#d00000"))

    # 同步鎖
    sx, sy = P["sync_pot"]
    dx, dy = P["dial"]
    b.append(text((sx + dx) / 2 + 4, 112, "同步鎖", weight="bold"))
    b.append(circle(sx, sy, 7))
    b.append(circle(sx, sy, 20, REF))
    b.append(text(sx, sy + 14, "旋鈕 ø7", size=2.4, color="#d00000"))
    r = 21
    b.append(f'<path d="M {dx - r} {dy} A {r} {r} 0 0 1 {dx + r} {dy}" stroke="#000" stroke-width="0.3" fill="none"/>')
    import math
    for k in range(10):                      # 刻度 0–9，每格 20°（0＝左、9＝右）
        a = math.radians(180 - 20 * k)
        b.append(f'<line x1="{dx + (r - 4) * math.cos(a):.2f}" y1="{dy - (r - 4) * math.sin(a):.2f}" '
                 f'x2="{dx + r * math.cos(a):.2f}" y2="{dy - r * math.sin(a):.2f}" stroke="#000" stroke-width="0.3"/>')
        b.append(text(dx + (r + 3) * math.cos(a), dy - (r + 3) * math.sin(a) + 1, str(k), size=2.6))
    b.append(text(dx, dy - r - 7, "SG90 指針刻度 0–9（印出來貼上）", size=2.4, color="#555"))
    # SG90：轉軸在刻度中心，本體往右
    body_x0 = dx - 5.9
    b.append(f'<rect x="{body_x0:.2f}" y="{dy - 6.25:.2f}" width="23" height="12.5" {CUT}/>')
    b.append(circle(dx, dy, 4, REF))
    tab_c = body_x0 + 11.5
    for hx in (-13.75, 13.75):
        b.append(circle(tab_c + hx, dy, 2))
    b.append(dim_note(dx + 2, dy + 11, "SG90 方孔 23×12.5＋M2 孔 ×2"))
    b.append(dim_note(dx + 2, dy + 14.2, "本體從上方塞入，耳片壓在面板上"))

    # 圖例
    b.append(text(12, H - 4, "紅線＝切割／開孔　灰虛線＝模組外框或面板下的零件（不切）　單位 mm　1:1", size=2.6, anchor="start", color="#555"))
    return b


# ---------------- 盒內底板（俯視） ----------------
def interior():
    b = []
    b.append(f'<rect x="0" y="0" width="{W}" height="{H}" rx="3" stroke="#000" stroke-width="0.4" fill="none"/>')
    b.append(f'<rect x="{T}" y="{T}" width="{W - 2 * T}" height="{H - 2 * T}" {REF}/>')

    def part(x, y, w, h, name, sub, fill):
        b.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="1.5" fill="{fill}" stroke="#333" stroke-width="0.3"/>')
        b.append(text(x + w / 2, y + h / 2 - 1, name, size=3.6, weight="bold"))
        b.append(text(x + w / 2, y + h / 2 + 4, sub, size=2.6, color="#333"))

    part(10, 8, 85, 56, "Raspberry Pi 4", "85×56，高約 20（含線約 35）", "#e8f1fb")
    part(165, 8, 101.5, 53.3, "Arduino Mega 2560", "101.5×53.3，USB-B 朝右牆", "#eaf6ea")
    part(6, 100, 140, 68, "行動電源", "約 140×68×16（依實物），充電孔朝左牆", "#fdf0e0")
    part(156, 112, 82, 55, "半尺寸麵包板", "82×55", "#f3eafb")

    # 面板上方元件投影（深度提示）
    def shadow(cx, cy, d, label):
        b.append(circle(cx, cy, d, REF))
        b.append(text(cx, cy + d / 2 + 3, label, size=2.3, color="#777"))

    shadow(*P["button"], 26, "大按鈕：面板下 45–60 mm")
    for dx, dy in [(0, -28), (0, 28), (-28, 0), (28, 0)]:
        b.append(circle(P["dpad"][0] + dx, P["dpad"][1] + dy, 24, REF))
    b.append(text(P["dpad"][0], P["dpad"][1] + 1, "方向鍵：面板下約 30 mm", size=2.3, color="#777"))

    # 側面開孔
    b.append(f'<line x1="{W}" y1="20" x2="{W}" y2="34" stroke="#d00000" stroke-width="1.2"/>')
    b.append(text(W - 2, 68, "右牆：Mega USB-B 孔 13×12", size=2.4, anchor="end", color="#d00000"))
    b.append(f'<line x1="0" y1="120" x2="0" y2="136" stroke="#d00000" stroke-width="1.2"/>')
    b.append(text(2, 96, "左牆：行動電源充電孔", size=2.4, anchor="start", color="#d00000"))

    b.append(text(8, H - 10, "方向鍵在行動電源正上方：按鈕底部離底板還有約 40 mm，高度不衝突", size=2.4, anchor="start", color="#777"))
    b.append(text(8, H - 6, f"盒子外尺寸 {W}×{H}×{BOX_H} mm、板厚 {T} mm、內高約 {BOX_H - 2 * T} mm；灰虛線＝面板上元件的投影", size=2.6, anchor="start", color="#555"))
    return b


if __name__ == "__main__":
    (OUT / "panel-layout.svg").write_text(svg(W, H, panel(), "Cross Defuse 炸彈盒上蓋面板配置（初稿）"), encoding="utf-8")
    (OUT / "interior-layout.svg").write_text(svg(W, H, interior(), "Cross Defuse 炸彈盒內部配置（初稿）"), encoding="utf-8")
    (OUT / "page1.svg").write_text(page("炸彈盒上蓋面板配置（初稿）", "1:1 列印（A4 橫向、縮放選「實際大小／100%」）；可以直接當紙板簡易版的開孔模板", panel()), encoding="utf-8")
    (OUT / "page2.svg").write_text(page("炸彈盒內部配置（俯視，初稿）", "底板上的零件位置；尺寸多為常見規格，拿到實物後要再量", interior()), encoding="utf-8")
    print("ok")
