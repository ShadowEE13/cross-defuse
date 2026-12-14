"""每局出題：炸彈序號與各模組的答案（manuals/puzzle-rules.md；PROTOCOL 4.2）。

只有邏輯、不碰 I/O，可以直接用 pytest 測。規則表照 puzzle-rules.md 寫成下面的資料，
改規則表時要一起改這裡、PROTOCOL 和 Unity 牆上的線索。

    序號      0000–9999 隨機（固定 4 個字元）。第一位決定按鈕短按／長按，最後一位決定拔哪條線
    按鈕      第一位奇數 TAP、偶數（含 0）HOLD；顏色隨機，數字查燈色表（TAP 也照樣送顏色和數字）
    摩斯碼    8 個單字隨機選一個，送單字和旋鈕檔位（0–7）。Arduino 沒做這個模組（12/8 砍掉），
              features.morse 一定是 false，所以 demo 不會送；照規則表保留，測試照樣測
    同步鎖    旋鈕目標、拉桿目標各 1–8（避開兩端），兩個不一樣
    拔線      序號最後一位查拔線表，線號 1–5（紅、黃、綠、藍、白）
"""

from __future__ import annotations

import random
from dataclasses import dataclass

# 按鈕：RGB LED 的顏色 → 長按時要在倒數出現哪個數字時放開
BUTTON_DIGITS = {"R": 1, "B": 4, "Y": 5, "W": 3}

# 摩斯碼（未實作）：單字 → 旋鈕檔位（頻率 3.505 + 0.010 × 檔位 MHz）
MORSE_SLOTS = {"BEAM": 0, "SLIP": 1, "TEAM": 2, "TRIP": 3,
               "SLOT": 4, "TRIM": 5, "SPIT": 6, "BEAT": 7}

# 同步鎖目標的範圍（刻度 0–9，避開兩端）
SYNC_MIN, SYNC_MAX = 1, 8

# 拔線：序號最後一位 → 線號（1 紅、2 黃、3 綠、4 藍、5 白）
WIRE_BY_LAST_DIGIT = {0: 4, 1: 4, 2: 1, 3: 1, 4: 5, 5: 5, 6: 2, 7: 2, 8: 3, 9: 3}


def button_mode(serial: str) -> str:
    """序號第一位奇數 TAP（短按）、偶數 HOLD（長按）。"""
    return "TAP" if int(serial[0]) % 2 else "HOLD"


def wire_for(serial: str) -> int:
    """序號最後一位查拔線表。"""
    return WIRE_BY_LAST_DIGIT[int(serial[-1])]


@dataclass(frozen=True)
class Puzzle:
    serial: str          # 4 個數字字元，例 "0427"
    button_color: str    # R／B／Y／W
    morse_word: str
    sync_knob: int       # 旋鈕目標（顯示在 VR 門上）
    sync_lever: int      # 拉桿目標（顯示在實體 LCD）

    @property
    def button_mode(self) -> str:
        return button_mode(self.serial)

    @property
    def button_digit(self) -> int:
        return BUTTON_DIGITS[self.button_color]

    @property
    def morse_slot(self) -> int:
        return MORSE_SLOTS[self.morse_word]

    @property
    def wire(self) -> int:
        return wire_for(self.serial)

    def cfg_args(self, morse: bool = True) -> list[tuple[object, ...]]:
        """開局要送的 CFG（不含 "CFG" 本身），順序照 PROTOCOL 4.2：
        CFG,SERIAL → 各啟用模組的 CFG（BUTTON → MORSE → SYNC → WIRES）。
        摩斯碼沒啟用時不送 CFG,MORSE。"""
        args: list[tuple[object, ...]] = [
            ("SERIAL", self.serial),
            ("BUTTON", self.button_mode, self.button_color, self.button_digit),
        ]
        if morse:
            args.append(("MORSE", self.morse_word, self.morse_slot))
        args.append(("SYNC", self.sync_knob, self.sync_lever))
        args.append(("WIRES", self.wire))
        return args

    def describe(self) -> str:
        """log 用的一行答案（方便測試時對照）。"""
        return (f"序號 {self.serial}、按鈕 {self.button_mode} {self.button_color} {self.button_digit}、"
                f"摩斯 {self.morse_word} 檔 {self.morse_slot}、同步鎖 旋鈕 {self.sync_knob} 拉桿 "
                f"{self.sync_lever}、拔線 {self.wire}")


def generate(rng: random.Random | int | None = None) -> Puzzle:
    """出一局的題目。rng：random.Random、整數種子或 None（隨機）。

    每局都抽一樣多次亂數（摩斯碼沒啟用也照抽），同一個種子出的題目不會因為開關不同而改變。
    """
    if not isinstance(rng, random.Random):
        rng = random.Random(rng)
    serial = f"{rng.randrange(10000):04d}"
    color = rng.choice(sorted(BUTTON_DIGITS))
    word = rng.choice(sorted(MORSE_SLOTS))
    knob, lever = rng.sample(range(SYNC_MIN, SYNC_MAX + 1), 2)  # 兩個一定不一樣
    return Puzzle(serial, color, word, knob, lever)
