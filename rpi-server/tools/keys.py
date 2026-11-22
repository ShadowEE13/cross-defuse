"""fake_unity.py、fake_arduino.py 共用的鍵盤快捷鍵。只用 Python 標準函式庫。

    start／reset    假 Unity：START,<自動編號>／RESET,<自動編號>（PROTOCOL 4.8，不用 --debug）
                    假 Arduino、假 Unity --remote：DEBUG,START／DEBUG,RESET（伺服器要加 --debug）
    fail <名稱>     FAIL,<自動編號>,<名稱>，例如 fail BUTTON → FAIL,1,BUTTON
    solved <名稱>   SOLVED,<自動編號>,<名稱>
    其他任何文字    原封不動送出（可以手打 seq 測重送：FAIL,1,BUTTON 打兩次）

MapView：收到 MAP、POS 時在終端機畫出地圖（@＝平台）。
"""

from __future__ import annotations

import itertools


class Keys:
    """seq_start：第一個自動編號。假 Arduino 從 1 開始；假 Unity 照 Unity 的做法
    用啟動時的 Unix 毫秒（PROTOCOL 4.4）。
    unity_start：True 時 start／reset 送 START,<seq>／RESET,<seq>，False 時送 DEBUG,…。"""

    def __init__(self, extra: dict[str, str] | None = None, seq_start: int = 1,
                 unity_start: bool = False) -> None:
        self._seq = itertools.count(seq_start)
        self._extra = extra or {}
        self.unity_start = unity_start

    @property
    def help(self) -> str:
        if self.unity_start:
            start = "start／reset＝送 START／RESET（自動編 seq）"
        else:
            start = "start／reset＝DEBUG,START／DEBUG,RESET（伺服器要 --debug）"
        return start + "；fail X、solved X 自動編 seq；其他文字直接送出；q 結束"

    def translate(self, text: str) -> str:
        if text in self._extra:
            return self._extra[text]
        low = text.lower()
        if low in ("start", "reset"):
            if self.unity_start:
                return f"{low.upper()},{next(self._seq)}"
            return f"DEBUG,{low.upper()}"
        parts = text.split()
        if len(parts) == 2 and parts[0].lower() in ("fail", "solved"):
            return f"{parts[0].upper()},{next(self._seq)},{parts[1].upper()}"
        return text


class StateFilter:
    """STATE 每 200 ms 一行會洗版：預設只在內容改變時印（倒數時大約每秒一行）。"""

    def __init__(self, show_all: bool) -> None:
        self.show_all = show_all
        self._last = ""

    def should_print(self, line: str) -> bool:
        if not line.startswith("STATE") or self.show_all:
            return True
        if line == self._last:
            return False
        self._last = line
        return True


class MapView:
    """收到 MAP 之後，每次收到 POS 就畫出地圖（@＝平台），方便不看點矩陣也能測。

    格子：. 空格、T 尖刺球、1–9 線索、E 出口（PROTOCOL 4.2）。收到 STAGE,IDLE 時清掉。
    """

    def __init__(self) -> None:
        self.width = self.height = 0
        self.cells = ""

    def feed(self, line: str) -> str | None:
        """傳入收到的一行；要畫圖時回傳畫好的字串，不用畫時回傳 None。"""
        parts = line.strip().split(",")
        try:
            if parts[0] == "MAP" and len(parts) == 4:
                w, h = int(parts[1]), int(parts[2])
                if len(parts[3]) == w * h:
                    self.width, self.height, self.cells = w, h, parts[3]
            elif parts[0] == "POS" and len(parts) == 3 and self.cells:
                return self.render((int(parts[1]), int(parts[2])))
            elif parts[:2] == ["STAGE", "IDLE"]:
                self.cells = ""
        except ValueError:
            pass
        return None

    def render(self, pos: tuple[int, int]) -> str:
        rows = []
        for y in range(self.height):
            row = self.cells[y * self.width:(y + 1) * self.width]
            rows.append("       " + " ".join("@" if (x, y) == pos else c for x, c in enumerate(row)))
        return "\n".join(rows)
