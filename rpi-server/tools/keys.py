"""fake_unity.py、fake_arduino.py 共用的鍵盤快捷鍵。只用 Python 標準函式庫。

    start／reset    假 Unity：START,<自動編號>／RESET,<自動編號>（PROTOCOL 4.8，不用 --debug）
                    假 Arduino、假 Unity --remote：DEBUG,START／DEBUG,RESET（伺服器要加 --debug）
    fail <名稱>     FAIL,<自動編號>,<名稱>，例如 fail BUTTON → FAIL,1,BUTTON
    solved <名稱>   SOLVED,<自動編號>,<名稱>
    pot <0–100>     POT,<值>（假 Arduino 的同步鎖旋鈕）
    lever <0–100>   LEVER,<值>（假 Unity 的 VR 拉桿）
    aim             對準這局的目標：假 Arduino 送旋鈕目標的 POT、假 Unity 送拉桿目標的 LEVER
                    （目標從收到的 CFG,SYNC 來，見 SyncTargets）
    其他任何文字    原封不動送出（可以手打 seq 測重送：FAIL,1,BUTTON 打兩次）

MapView：收到 MAP、POS 時在終端機畫出地圖（@＝平台）。
"""

from __future__ import annotations

import itertools
from typing import Callable


class Keys:
    """seq_start：第一個自動編號。假 Arduino 從 1 開始；假 Unity 照 Unity 的做法
    用啟動時的 Unix 毫秒（PROTOCOL 4.4）。
    unity_start：True 時 start／reset 送 START,<seq>／RESET,<seq>，False 時送 DEBUG,…。"""

    def __init__(self, extra: dict[str, str] | None = None, seq_start: int = 1,
                 unity_start: bool = False,
                 dynamic: dict[str, Callable[[], str | None]] | None = None) -> None:
        self._seq = itertools.count(seq_start)
        self._extra = extra or {}
        self._dynamic = dynamic or {}  # 每次打都重新算的快捷鍵（例如 aim）；回傳 None＝不送
        self.unity_start = unity_start

    @property
    def help(self) -> str:
        if self.unity_start:
            start = "start／reset＝送 START／RESET（自動編 seq）"
        else:
            start = "start／reset＝DEBUG,START／DEBUG,RESET（伺服器要 --debug）"
        return (start + "；fail X、solved X 自動編 seq；pot N／lever N；aim＝對準同步鎖目標；"
                "其他文字直接送出；q 結束")

    def translate(self, text: str) -> str | None:
        """把打的字換成要送的一行；回傳 None 時不送（例如 aim 還不知道目標）。"""
        if text in self._extra:
            return self._extra[text]
        low = text.lower()
        if low in self._dynamic:
            return self._dynamic[low]()
        if low in ("start", "reset"):
            if self.unity_start:
                return f"{low.upper()},{next(self._seq)}"
            return f"DEBUG,{low.upper()}"
        parts = text.split()
        if len(parts) == 2 and parts[0].lower() in ("fail", "solved"):
            return f"{parts[0].upper()},{next(self._seq)},{parts[1].upper()}"
        if len(parts) == 2 and parts[0].lower() in ("pot", "lever"):
            return f"{parts[0].upper()},{parts[1]}"
        return text


class StateFilter:
    """STATE（每 200 ms）和 SYNC 時跟在後面重送的 POT 會洗版：預設只在內容改變時印。"""

    QUIET = ("STATE", "POT")

    def __init__(self, show_all: bool) -> None:
        self.show_all = show_all
        self._last: dict[str, str] = {}

    def should_print(self, line: str) -> bool:
        cmd = line.split(",", 1)[0]
        if cmd not in self.QUIET or self.show_all:
            return True
        if self._last.get(cmd) == line:
            return False
        self._last[cmd] = line
        return True


class SyncTargets:
    """記住這局 CFG,SYNC 的目標，給 aim 快捷鍵用（PROTOCOL 4.2、4.6）。

    CFG,SYNC,<旋鈕目標>,<拉桿目標> 的刻度是 1–8，換成 0–100 是 目標 × 100 / 9（四捨五入）。
    收到 STAGE,IDLE 時清掉。
    """

    def __init__(self) -> None:
        self.knob: int | None = None
        self.lever: int | None = None

    def feed(self, line: str) -> None:
        parts = line.strip().split(",")
        if parts[:2] == ["CFG", "SYNC"] and len(parts) == 4:
            try:
                self.knob, self.lever = int(parts[2]), int(parts[3])
            except ValueError:
                pass
        elif parts[:2] == ["STAGE", "IDLE"]:
            self.knob = self.lever = None

    @staticmethod
    def to_value(step: int) -> int:
        return round(step * 100 / 9)

    def aim(self, cmd: str) -> str | None:
        """cmd 是 POT（旋鈕目標）或 LEVER（拉桿目標）；還沒收到 CFG,SYNC 時回傳 None。"""
        target = self.knob if cmd == "POT" else self.lever
        if target is None:
            print("[aim] 還沒收到這局的 CFG,SYNC，不知道目標")
            return None
        return f"{cmd},{self.to_value(target)}"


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
