"""隨機密室地圖＋BFS 檢查＋平台移動（PROTOCOL v0.4 4.2、4.5）。

只有邏輯、不碰 I/O，可以直接用 pytest 測。

座標：x 是行（0＝最左）、y 是列（0＝最上），跟點矩陣一樣由上往下、由左往右數。
起點放在最下面一列（實體玩家那一側），出口放在最上面一列，各自隨機選一行。

格子字元（和 PROTOCOL v0.4 的 MAP 一致）：
    .     空格
    T     陷阱（浮空尖刺球，整場常駐在這一格晃動，由 Unity 自己播；平台可以直接移進去）
    1–9   線索（數字＝VR 牆上的第幾則線索：1 按鈕、2 摩斯碼）
    E     出口（只有一個）
起點不寫進 MAP，另外用 POS 傳；起點一定是空格。

平台規則（v0.4）：移進尖刺球格跟一般格子一樣，照常移動、照常送 POS；被尖刺球撞到由 Unity
送 FAIL,TRAP，跟平台在哪一格無關（game.py 處理）。撞牆不動、不算失誤。見 move()。
v0.3 的「尖刺球挑戰」（移進去要鎖住、被碰到退回上一格）已刪除。
"""
from __future__ import annotations

import random
from collections import deque
from dataclasses import dataclass
from typing import Iterable, Optional, Union

EMPTY = "."
TRAP = "T"
EXIT = "E"
CLUE_CHARS = "123456789"

# DIR 指令的方向代號（PROTOCOL 4.5：UP／DOWN／LEFT／RIGHT，以點矩陣的上下左右為準）
DIRS = {
    "UP": (0, -1),
    "DOWN": (0, 1),
    "LEFT": (-1, 0),
    "RIGHT": (1, 0),
}

Pos = tuple[int, int]


class MapGenError(RuntimeError):
    """參數不合理，或試了 max_tries 次都生不出合格地圖。"""


@dataclass(frozen=True)
class GameMap:
    width: int
    height: int
    cells: str          # 長度 width*height，逐列（row-major）排列
    start: Pos

    # ---------- 查詢 ----------
    def cell(self, pos: Pos) -> str:
        x, y = pos
        return self.cells[y * self.width + x]

    def in_bounds(self, pos: Pos) -> bool:
        x, y = pos
        return 0 <= x < self.width and 0 <= y < self.height

    def is_trap(self, pos: Pos) -> bool:
        return self.cell(pos) == TRAP

    @property
    def exit(self) -> Pos:
        i = self.cells.index(EXIT)
        return (i % self.width, i // self.width)

    @property
    def traps(self) -> list[Pos]:
        return [self._pos(i) for i, c in enumerate(self.cells) if c == TRAP]

    @property
    def clues(self) -> dict[int, Pos]:
        return {int(c): self._pos(i) for i, c in enumerate(self.cells) if c in CLUE_CHARS}

    def _pos(self, i: int) -> Pos:
        return (i % self.width, i // self.width)

    # ---------- 輸出 ----------
    def to_field(self) -> str:
        """MAP 指令的 <格子> 欄位。"""
        return self.cells

    def to_map_line(self) -> str:
        """完整的 MAP 指令（不含換行），8×8 時 72 字元，低於一行 95 字元的上限。"""
        return f"MAP,{self.width},{self.height},{self.cells}"

    def to_pos_line(self, pos: Optional[Pos] = None) -> str:
        x, y = pos if pos is not None else self.start
        return f"POS,{x},{y}"

    def render(self, pos: Optional[Pos] = None) -> str:
        """除錯用：每列一行，平台位置畫成 @。"""
        pos = self.start if pos is None else pos
        rows = []
        for y in range(self.height):
            row = []
            for x in range(self.width):
                row.append("@" if (x, y) == pos else self.cell((x, y)))
            rows.append(" ".join(row))
        return "\n".join(rows)

    @classmethod
    def from_field(cls, width: int, height: int, field: str, start: Pos) -> "GameMap":
        """從 MAP 欄位還原（測試、假 Unity／假 Arduino 用）。"""
        if len(field) != width * height:
            raise ValueError(f"格子數 {len(field)} 不等於 {width}×{height}")
        bad = set(field) - set(EMPTY + TRAP + EXIT + CLUE_CHARS)
        if bad:
            raise ValueError(f"不認得的格子字元：{''.join(sorted(bad))}")
        if field.count(EXIT) != 1:
            raise ValueError("出口 E 要剛好一個")
        return cls(width, height, field, start)


# ---------- BFS ----------
def neighbors(gmap: GameMap, pos: Pos) -> Iterable[Pos]:
    x, y = pos
    for dx, dy in DIRS.values():
        n = (x + dx, y + dy)
        if gmap.in_bounds(n):
            yield n


def bfs(gmap: GameMap, src: Pos, avoid_traps: bool = True) -> dict[Pos, int]:
    """從 src 出發能走到的每一格與步數。avoid_traps=False 時當作沒有陷阱。"""
    dist = {src: 0}
    q = deque([src])
    while q:
        cur = q.popleft()
        for n in neighbors(gmap, cur):
            if n in dist or (avoid_traps and gmap.is_trap(n)):
                continue
            dist[n] = dist[cur] + 1
            q.append(n)
    return dist


def safe_path(gmap: GameMap, src: Pos, dst: Pos) -> Optional[list[Pos]]:
    """不經過陷阱、從 src 到 dst 的最短路線（含頭尾）；走不到回傳 None。"""
    prev: dict[Pos, Optional[Pos]] = {src: None}
    q = deque([src])
    while q:
        cur = q.popleft()
        if cur == dst:
            path = []
            node: Optional[Pos] = cur
            while node is not None:
                path.append(node)
                node = prev[node]
            return path[::-1]
        for n in neighbors(gmap, cur):
            if n not in prev and not gmap.is_trap(n):
                prev[n] = cur
                q.append(n)
    return None


def check(gmap: GameMap, require_detour: bool = True) -> list[str]:
    """回傳不合格的原因；空清單＝合格。"""
    problems = []
    if gmap.cells.count(EXIT) != 1:
        return ["出口 E 不是剛好一個"]
    if not gmap.in_bounds(gmap.start) or gmap.cell(gmap.start) != EMPTY:
        return ["起點不是空格"]
    reach = bfs(gmap, gmap.start)
    if gmap.exit not in reach:
        problems.append("出口走不到")
    for n, p in gmap.clues.items():
        if p not in reach:
            problems.append(f"線索 {n} 走不到")
    if require_detour and gmap.exit in reach:
        free = bfs(gmap, gmap.start, avoid_traps=False)[gmap.exit]
        if reach[gmap.exit] <= free:
            problems.append("直走就能到出口，陷阱沒有擋路")
    return problems


# ---------- 平台移動 ----------
@dataclass(frozen=True)
class MoveResult:
    pos: Pos            # 移動後平台所在的格子
    moved: bool         # 有沒有真的換格子（撞牆時 False）


def move(gmap: GameMap, pos: Pos, direction: str) -> MoveResult:
    """平台往 direction 移一格（PROTOCOL v0.4 4.5）。

    - 出界（撞牆）：不動、不算失誤、不送任何訊息（moved=False）。
    - 其他（包括尖刺球格、線索格、出口）：移過去。
    """
    try:
        dx, dy = DIRS[direction.upper()]
    except KeyError as e:
        raise ValueError(f"不認得的方向：{direction!r}") from e
    target = (pos[0] + dx, pos[1] + dy)
    if not gmap.in_bounds(target):
        return MoveResult(pos, False)
    return MoveResult(target, True)


# ---------- 生成 ----------
def generate(
    rng: Union[random.Random, int, None] = None,
    width: int = 8,
    height: int = 8,
    n_traps: int = 12,
    n_clues: int = 2,
    require_detour: bool = True,
    min_clue_distance: int = 3,
    max_tries: int = 2000,
) -> GameMap:
    """生一張合格的地圖。

    rng：random.Random、整數種子（--seed 用，同一個種子一定生出同一張圖）或 None（隨機）。
    合格條件（PROTOCOL v0.4 4.2）：
      - 起點在最下面一列、而且是空格；出口在最上面一列、只有一個；
      - 從起點不經過尖刺球就能走到出口和每一個線索（BFS）；
      - 線索離起點至少 min_clue_distance 步（不然一開局就站在線索旁）；
      - require_detour=True 時，不能直直走到出口：至少有一顆尖刺球擋在最短路線上，逼玩家溝通繞路。
    """
    if not isinstance(rng, random.Random):
        rng = random.Random(rng)
    if width < 3 or height < 3:
        raise MapGenError("地圖至少 3×3")
    if not 1 <= n_clues <= len(CLUE_CHARS):
        raise MapGenError("線索數要在 1–9 之間")
    free_cells = width * height - 2 - n_clues   # 扣掉起點、出口、線索
    if n_traps < 0 or n_traps > free_cells:
        raise MapGenError(f"陷阱數 {n_traps} 不合理（最多 {free_cells}）")
    if n_traps > width * height // 2:
        raise MapGenError("陷阱超過一半格子，幾乎不可能有路")

    for _ in range(max_tries):
        start = (rng.randrange(width), height - 1)
        exit_ = (rng.randrange(width), 0)
        cells = [EMPTY] * (width * height)
        cells[exit_[1] * width + exit_[0]] = EXIT

        # 線索：離起點夠遠的空格
        candidates = [
            (x, y) for y in range(height) for x in range(width)
            if (x, y) not in (start, exit_)
            and abs(x - start[0]) + abs(y - start[1]) >= min_clue_distance
        ]
        if len(candidates) < n_clues:
            raise MapGenError("地圖太小，放不下這麼多線索")
        for i, (x, y) in enumerate(rng.sample(candidates, n_clues), start=1):
            cells[y * width + x] = str(i)

        # 尖刺球：剩下的空格
        empties = [i for i, c in enumerate(cells) if c == EMPTY and i != start[1] * width + start[0]]
        for i in rng.sample(empties, n_traps):
            cells[i] = TRAP

        gmap = GameMap(width, height, "".join(cells), start)
        if not check(gmap, require_detour):
            return gmap
    raise MapGenError(f"試了 {max_tries} 次都生不出合格地圖，請減少陷阱數或關掉 require_detour")
