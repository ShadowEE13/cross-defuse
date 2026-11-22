"""fake_unity.py、fake_arduino.py 共用的鍵盤快捷鍵。只用 Python 標準函式庫。

    start／reset    假 Unity：START,<自動編號>／RESET,<自動編號>（PROTOCOL 4.8，不用 --debug）
                    假 Arduino、假 Unity --remote：DEBUG,START／DEBUG,RESET（伺服器要加 --debug）
    fail <名稱>     FAIL,<自動編號>,<名稱>，例如 fail BUTTON → FAIL,1,BUTTON
    solved <名稱>   SOLVED,<自動編號>,<名稱>
    其他任何文字    原封不動送出（可以手打 seq 測重送：FAIL,1,BUTTON 打兩次）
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
