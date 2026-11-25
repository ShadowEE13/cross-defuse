"""指令格式：ASCII 文字，一行一則，以 \\n 結尾。

    指令[,參數1,參數2,...]\\n

細節見 protocol/PROTOCOL.md 第 2 節。
"""

from __future__ import annotations

import re
from dataclasses import dataclass

# 指令全大寫，用底線分隔，例如 GAME_START
_CMD_RE = re.compile(r"^[A-Z][A-Z0-9_]*$")

# 收：一行最長幾個字元（不含 \n）；超過就整行丟掉，避免雜訊塞滿記憶體
MAX_LINE_LEN = 256
# 送：Arduino 的收行緩衝是 96 bytes，所以送出的一行最多 95 字元（不含 \n）
MAX_OUT_LEN = 95


class ProtocolError(ValueError):
    """收到無法解析的行。"""


def _is_token(s: str) -> bool:
    """參數只能用可列印、不含空白的 ASCII（! 到 ~，也就是 33–126）。

    收到的 bytes 是用 errors="replace" 解碼的，非 ASCII 會變成 U+FFFD，
    在這裡一律擋掉，不讓它進到遊戲邏輯或被原樣送出去。
    """
    return s != "" and all("!" <= ch <= "~" for ch in s)


@dataclass(frozen=True)
class Message:
    cmd: str
    args: tuple[str, ...] = ()

    def arg_int(self, index: int) -> int:
        """把第 index 個參數轉成整數；格式不對時丟 ProtocolError。"""
        try:
            return int(self.args[index])
        except (IndexError, ValueError) as exc:
            raise ProtocolError(f"{self.cmd} 的第 {index + 1} 個參數不是整數") from exc

    def __str__(self) -> str:
        return ",".join((self.cmd, *self.args))


def parse_line(line: str) -> Message | None:
    """把一行文字拆成 Message。

    - 會去掉行尾的 \\r、\\n（Arduino 的 Serial.println() 送 \\r\\n）
    - 空行回傳 None
    - 格式不對丟 ProtocolError（呼叫端回覆 ERR,<原始內容>）
    """
    text = line.strip("\r\n")
    if not text.strip():
        return None
    if len(text) > MAX_LINE_LEN:
        raise ProtocolError("這一行太長")
    parts = text.split(",")
    cmd = parts[0]
    if not _CMD_RE.match(cmd):
        raise ProtocolError(f"指令名稱不合法：{cmd!r}")
    args = tuple(parts[1:])
    for arg in args:
        if not _is_token(arg):
            raise ProtocolError("參數不能是空的，也只能用不含空白的 ASCII")
    return Message(cmd, args)


def format_msg(cmd: str, *args: object) -> str:
    """組出一行指令（含結尾 \\n）。參數會轉成字串，不能含逗號或空白。"""
    if not _CMD_RE.match(cmd):
        raise ValueError(f"指令名稱不合法：{cmd!r}")
    parts = [cmd]
    for arg in args:
        s = str(arg)
        if "," in s or not _is_token(s):
            raise ValueError(f"參數不能是空的、不能含逗號，也只能用不含空白的 ASCII：{s!r}")
        parts.append(s)
    line = ",".join(parts)
    if len(line) > MAX_OUT_LEN:
        raise ValueError(f"一行超過 {MAX_OUT_LEN} 字元，Arduino 收不下：{line[:20]}…")
    return line + "\n"


class LineBuffer:
    """把一段一段收到的 bytes 湊成完整的行。

    序列埠一次 read() 可能只拿到半行（例如 b"STA" 再 b"TE,287\\n"），
    所以先累積起來，遇到 \\n 才切出一行。
    """

    def __init__(self, max_len: int = MAX_LINE_LEN) -> None:
        self._buf = bytearray()
        self._max_len = max_len
        self._overflow = False

    def feed(self, data: bytes) -> list[str]:
        lines: list[str] = []
        for b in data:
            if b == 0x0A:  # \n
                if not self._overflow and self._buf:
                    lines.append(self._buf.decode("ascii", errors="replace").rstrip("\r"))
                self._buf.clear()
                self._overflow = False
            elif self._overflow:
                continue
            elif len(self._buf) >= self._max_len:
                self._buf.clear()
                self._overflow = True  # 這一行太長，等下一個 \n 再重新開始
            else:
                self._buf.append(b)
        return lines
