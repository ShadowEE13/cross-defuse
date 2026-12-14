"""產生 VR 端用的貼圖（Cross Defuse，Unity 美術包 ①、密室版）。

用法（在 repo 根目錄）：
    python unity/tools/generate_textures.py

輸出到 unity/CrossDefuseVR/Assets/_Project/Resources/Textures/，執行時用 Resources.Load 讀取。
需要 numpy、Pillow。亂數種子固定，每次產生的圖都一樣。
"""

from pathlib import Path

import numpy as np
from PIL import Image

OUT = Path(__file__).resolve().parent.parent / "CrossDefuseVR" / "Assets" / "_Project" / "Resources" / "Textures"
RNG = np.random.default_rng(20261210)


def save(name: str, rgb: np.ndarray) -> None:
    """rgb 是 0～1 的浮點陣列（高, 寬, 3），存成 8 位元 sRGB PNG。"""
    OUT.mkdir(parents=True, exist_ok=True)
    data = (np.clip(rgb, 0.0, 1.0) * 255.0 + 0.5).astype(np.uint8)
    Image.fromarray(data, "RGB").save(OUT / name)
    print(f"{name}: {rgb.shape[1]}x{rgb.shape[0]}")


def smooth_noise(height: int, width: int, cell: int) -> np.ndarray:
    """低頻雜訊：小格亂數放大後平滑，0～1。"""
    small = RNG.random((height // cell + 2, width // cell + 2))
    image = Image.fromarray((small * 255).astype(np.uint8), "L").resize(
        (width + 2 * cell, height + 2 * cell), Image.BICUBIC)
    return np.asarray(image, dtype=np.float32)[cell:cell + height, cell:cell + width] / 255.0


def brushed(height: int, width: int, strength: float) -> np.ndarray:
    """沿水平方向拉長的細紋，像拉絲金屬，平均 0。"""
    rows = RNG.normal(0.0, 1.0, (height, 1))
    streak = np.repeat(rows, width, axis=1)
    streak += RNG.normal(0.0, 0.35, (height, width))
    return streak * strength


def rect_line(height: int, width: int, inset: float, thickness: float) -> np.ndarray:
    """距離邊緣 inset 像素、寬 thickness 像素的矩形框，邊緣做 1 像素的柔化，0～1。"""
    y, x = np.mgrid[0:height, 0:width].astype(np.float32) + 0.5
    edge = np.minimum(np.minimum(x, width - x), np.minimum(y, height - y))
    return np.clip(1.0 - np.abs(edge - inset) / (thickness / 2.0) + 0.5, 0.0, 1.0)


def circles(height: int, width: int, centers, radius: float) -> np.ndarray:
    y, x = np.mgrid[0:height, 0:width].astype(np.float32) + 0.5
    mask = np.zeros((height, width), np.float32)
    for cx, cy in centers:
        d = np.hypot(x - cx, y - cy)
        mask = np.maximum(mask, np.clip(radius - d + 0.5, 0.0, 1.0))
    return mask


def tile_plate() -> None:
    """地圖格子頂面：深色金屬板、內縮一圈青色細線、四角螺絲。格子會再用 _BaseColor 染色。"""
    size = 256
    base = np.array([0.27, 0.28, 0.32], np.float32)
    shade = 0.85 + 0.3 * smooth_noise(size, size, 32)[..., None]
    rgb = base * shade + brushed(size, size, 0.012)[..., None]
    # 外框做一點倒角：最外 6 像素亮一點、再往內 2 像素暗一點。
    rgb += 0.05 * rect_line(size, size, 3.0, 6.0)[..., None]
    rgb -= 0.05 * rect_line(size, size, 7.0, 2.0)[..., None]
    line = rect_line(size, size, 16.0, 2.5)[..., None]
    rgb = rgb * (1 - line) + np.array([0.30, 0.62, 0.72]) * line
    bolts = circles(size, size, [(28, 28), (size - 28, 28), (28, size - 28), (size - 28, size - 28)], 5.0)[..., None]
    rgb = rgb * (1 - bolts) + np.array([0.42, 0.44, 0.48]) * bolts
    save("tile_plate.png", rgb)


def board_metal() -> None:
    """規則牌和刻度盤門板：很暗的藍灰拉絲金屬、細亮邊框。白字貼在上面，平均亮度要壓低。"""
    width, height = 512, 256
    base = np.array([0.055, 0.065, 0.085], np.float32)
    rgb = base * (0.9 + 0.2 * smooth_noise(height, width, 64)[..., None])
    rgb += brushed(height, width, 0.006)[..., None]
    y, x = np.mgrid[0:height, 0:width].astype(np.float32)
    vignette = (np.minimum(x, width - x) / width * 4).clip(0, 1) * (np.minimum(y, height - y) / height * 4).clip(0, 1)
    rgb *= (0.7 + 0.3 * vignette)[..., None]
    frame = rect_line(height, width, 5.0, 2.0)[..., None]
    rgb = rgb * (1 - frame) + np.array([0.30, 0.34, 0.40]) * frame
    save("board_metal.png", rgb)


def platform_plate() -> None:
    """移動平台頂面：鋼板防滑紋＋外圈黃黑警示斜紋。"""
    size = 512
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5
    rgb = np.array([0.30, 0.31, 0.33], np.float32) * (0.9 + 0.2 * smooth_noise(size, size, 64))[..., None]
    rgb += brushed(size, size, 0.01)[..., None]
    # 防滑紋：交錯的斜向小長條，亮面朝左上。
    pitch = 24.0
    u = (x + y) / pitch
    v = (x - y) / pitch
    cell_u = u - np.floor(u) - 0.5
    cell_v = v - np.floor(v) - 0.5
    flip = (np.floor(u) + np.floor(v)) % 2 == 0
    long_axis = np.where(flip, cell_u, cell_v)
    short_axis = np.where(flip, cell_v, cell_u)
    bump = np.clip(1.0 - (long_axis / 0.42) ** 2 - (short_axis / 0.12) ** 2, 0.0, 1.0)
    rgb += (0.10 * np.sqrt(bump))[..., None]
    # 外圈 44 像素的警示斜紋，跟中間之間一條暗線。
    edge = np.minimum(np.minimum(x, size - x), np.minimum(y, size - y))
    band = edge < 44.0
    stripe = ((x + y) / 40.0) % 2 < 1
    hazard = np.where(stripe[..., None], np.array([0.95, 0.72, 0.08]), np.array([0.06, 0.06, 0.06]))
    rgb = np.where(band[..., None], hazard * (0.92 + 0.1 * smooth_noise(size, size, 32))[..., None], rgb)
    rgb -= 0.12 * rect_line(size, size, 45.0, 3.0)[..., None]
    save("platform_plate.png", rgb)


def abyss_glow() -> None:
    """平台下方遠處的深淵底：中間微微發藍、往外變黑，加很淡的格線，移動時有遠近感。"""
    size = 512
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5
    r = np.hypot(x - size / 2, y - size / 2) / (size / 2)
    falloff = np.clip(1.0 - r, 0.0, 1.0) ** 1.6
    rgb = np.array([0.04, 0.10, 0.16], np.float32) * falloff[..., None]
    cell = 32.0
    gx = np.abs(((x / cell) % 1.0) - 0.5) * cell
    gy = np.abs(((y / cell) % 1.0) - 0.5) * cell
    grid = np.clip(1.5 - np.minimum(cell / 2 - gx, cell / 2 - gy), 0.0, 1.0)
    rgb += np.array([0.14, 0.36, 0.46]) * (grid * falloff)[..., None]
    save("abyss_glow.png", rgb)


# ---------- 密室版（feature/vr-escape-room） ----------

def wall_panel() -> None:
    """密室牆面：深色鋼板，一張圖代表 2×2 m，1 m 一道接縫、四角螺絲、中間一條橫向加強肋。"""
    size = 512
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5
    rgb = np.array([0.20, 0.21, 0.24], np.float32) * (0.85 + 0.3 * smooth_noise(size, size, 48))[..., None]
    rgb += brushed(size, size, 0.008)[..., None]
    # 每塊板子亮度稍微不同。
    half = size // 2
    for i in range(2):
        for j in range(2):
            rgb[j * half:(j + 1) * half, i * half:(i + 1) * half] *= 0.92 + 0.16 * RNG.random()
    # 接縫：每 256 像素一條暗線，旁邊一條亮邊。
    seam_x = np.minimum(x % half, half - x % half)
    seam_y = np.minimum(y % half, half - y % half)
    seam = np.clip(1.5 - np.minimum(seam_x, seam_y), 0.0, 1.0)
    rgb *= (1 - 0.75 * seam)[..., None]
    rgb += (0.05 * np.clip(2.5 - np.abs(np.minimum(seam_x, seam_y) - 3.0), 0.0, 1.0))[..., None]
    # 加強肋：每塊板子中間一條橫的亮暗線。
    rib = (y % half) - half / 2
    rgb += (0.04 * np.clip(1.5 - np.abs(rib + 2), 0, 1) - 0.05 * np.clip(1.5 - np.abs(rib - 2), 0, 1))[..., None]
    bolts = []
    for i in range(2):
        for j in range(2):
            for bx in (16, half - 16):
                for by in (16, half - 16):
                    bolts.append((i * half + bx, j * half + by))
    mask = circles(size, size, bolts, 5.0)[..., None]
    rgb = rgb * (1 - mask) + np.array([0.36, 0.37, 0.40]) * mask
    save("wall_panel.png", rgb)


def door_panel() -> None:
    """出口門：較亮的鋼板、橫向條紋、中間一條縫（像兩扇），下緣黃黑警示帶。"""
    width, height = 256, 512
    y, x = np.mgrid[0:height, 0:width].astype(np.float32) + 0.5
    rgb = np.array([0.30, 0.31, 0.34], np.float32) * (0.9 + 0.2 * smooth_noise(height, width, 48))[..., None]
    rgb += brushed(height, width, 0.01)[..., None]
    ribs = (y % 48) < 4
    rgb = np.where(ribs[..., None], rgb * 0.7, rgb)
    rgb *= (1 - 0.8 * np.clip(2.0 - np.abs(x - width / 2), 0, 1))[..., None]
    rgb += 0.06 * rect_line(height, width, 6.0, 4.0)[..., None]
    band = y > height * 0.86
    stripe = ((x + y) / 32.0) % 2 < 1
    hazard = np.where(stripe[..., None], np.array([0.95, 0.72, 0.08]), np.array([0.06, 0.06, 0.06]))
    rgb = np.where(band[..., None], hazard, rgb)
    save("door_panel.png", rgb)


def hazard_stripes() -> None:
    """門框、警告牌外框用的黃黑斜紋（可以重複）。"""
    size = 128
    y, x = np.mgrid[0:size, 0:size].astype(np.float32) + 0.5
    stripe = ((x + y) / 32.0) % 2 < 1
    rgb = np.where(stripe[..., None], np.array([0.95, 0.72, 0.08]), np.array([0.06, 0.06, 0.06]))
    rgb = rgb * (0.9 + 0.12 * smooth_noise(size, size, 16))[..., None]
    save("hazard_stripes.png", rgb)


def laser_glow() -> None:
    """雷射光束的橫切面：中間一條亮芯、兩邊柔和的光暈（白色，顏色由材質決定）。V 方向是光束寬度。"""
    width, height = 8, 64
    v = (np.arange(height, dtype=np.float32) + 0.5) / height - 0.5
    core = np.exp(-(v / 0.06) ** 2)
    halo = 0.35 * np.exp(-(v / 0.22) ** 2)
    value = np.clip(core + halo, 0, 1)
    value[0] = value[-1] = 0.0
    rgb = np.repeat(np.repeat(value[:, None, None], width, axis=1), 3, axis=2)
    save("laser_glow.png", rgb)


if __name__ == "__main__":
    tile_plate()
    board_metal()
    platform_plate()
    abyss_glow()
    wall_panel()
    door_panel()
    hazard_stripes()
    laser_glow()
