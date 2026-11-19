"""遊戲狀態機。

這裡只有邏輯，不碰網路和序列埠：
- 輸入：誰送了什麼（handle）、連線狀態（on_link）、現在幾點（tick）
- 輸出：要送什麼給誰（Outbound 清單），由 server.py 交給各連線送出

所以可以直接用 pytest 測，也能在 PC 上跑。時間一律用 time.monotonic() 的秒數。

開發順序（見 claude/Cross-Defuse-樹莓派-開發規劃.md）：
  ① 握手（這一版）
  ② 倒數、STATE、STRIKE、seq 去重、GAME_OVER
  ③ 地圖、平台   ④ 同步鎖   ⑤ 出題、STAGE、重開一局
"""

from __future__ import annotations

import logging
from dataclasses import dataclass
from enum import Enum

from .protocol import Message, format_msg

log = logging.getLogger("game")

# 連線名稱（也是 Outbound.dest）
PC = "pc"
ARDUINO = "arduino"
MAX78000 = "max78000"


@dataclass(frozen=True)
class Outbound:
    dest: str  # PC／ARDUINO／MAX78000
    line: str  # 含結尾 \n


class Phase(Enum):
    WAITING = "WAITING"  # 等 PC 和 Arduino 連上
    READY = "READY"      # 兩端都連上，可以開局（② 之後才有遊戲中的階段）


class Game:
    def __init__(self, cfg: dict | None = None) -> None:
        self.cfg = cfg or {}
        self.phase = Phase.WAITING
        self.pc_ready = False
        self.arduino_ready = False

    # --- 給 server.py 呼叫的三個入口 ---

    def on_link(self, source: str, ready: bool, now: float) -> list[Outbound]:
        """序列埠握手完成（ready=True）或斷線（ready=False）。"""
        if source == ARDUINO:
            self.arduino_ready = ready
            log.info("Arduino %s", "已連上" if ready else "斷線")
        return self._update_phase()

    def handle(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """處理一則已解析的訊息。"""
        out: list[Outbound] = []

        if source == PC and msg.cmd == "HELLO":
            # PC 每次啟動都會送 HELLO；② 起還要清掉 PC 的 seq 紀錄
            if not self.pc_ready:
                log.info("PC 已連上")
            self.pc_ready = True
            out.append(Outbound(PC, format_msg("ACK", "HELLO")))
            out += self._update_phase()
            return out

        if source == ARDUINO and msg.cmd == "HELLO":
            # Arduino 開機（setup() 結束）時會主動送 HELLO（PROTOCOL v0.3 4.1），
            # 收到就回 ACK,HELLO。開埠時 Arduino 會重開機，所以每次連上都會收到一次。
            # 遊戲中收到時要補送整局資料、清掉 seq 紀錄：② 起才有遊戲狀態，到時再加。
            log.info("Arduino 送來 HELLO（開機或重開機），回 ACK,HELLO")
            out.append(Outbound(ARDUINO, format_msg("ACK", "HELLO")))
            return out

        if msg.cmd == "ERR":
            log.warning("%s 回報看不懂：%s", source, ",".join(msg.args))
            return out

        if msg.cmd == "ACK":
            return out  # ② 起處理 ACK,<seq>

        log.debug("（還沒實作）%s：%s", source, msg)
        return out

    def tick(self, now: float) -> list[Outbound]:
        """主迴圈每 20 ms 呼叫一次。② 起在這裡倒數、定時廣播 STATE。"""
        return []

    # --- 內部 ---

    def _update_phase(self) -> list[Outbound]:
        both = self.pc_ready and self.arduino_ready
        if both and self.phase is Phase.WAITING:
            self.phase = Phase.READY
            log.info("PC 和 Arduino 都連上了，可以開局")
        elif not both and self.phase is Phase.READY:
            self.phase = Phase.WAITING
            log.info("有一端斷線，回到等待連線")
        return []
