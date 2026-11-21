"""遊戲狀態機。

這裡只有邏輯，不碰網路和序列埠：
- 輸入：誰送了什麼（handle）、連線狀態（on_link）、現在幾點（tick）
- 輸出：要送什麼給誰（Outbound 清單），由 server.py 交給各連線送出

所以可以直接用 pytest 測，也能在 PC 上跑。時間一律用 time.monotonic() 的秒數，
由呼叫端傳進來（測試時可以直接給假的時間）。

開發順序（見 claude/Cross-Defuse-樹莓派-開發規劃.md）：
  ① 握手
  ② 倒數、STATE、STRIKE、seq 去重與 ACK、GAME_OVER、HELLO 後補送（這一版）
  ③ 地圖、平台、尖刺球   ④ 同步鎖   ⑤ 出題、進 SYNC 的條件、結尾、勝負

協定以 protocol/PROTOCOL.md（v0.3）為準，各段註解標了對應的節。
"""

from __future__ import annotations

import logging
import math
from collections import deque
from dataclasses import dataclass

from .protocol import Message, ProtocolError, format_msg

log = logging.getLogger("game")

# 連線名稱（也是 Outbound.dest）
PC = "pc"
ARDUINO = "arduino"
MAX78000 = "max78000"

# PROTOCOL 3.1：階段
IDLE, EXPLORE, SYNC, DEFUSE, UNLOCK, FINAL, OVER = (
    "IDLE", "EXPLORE", "SYNC", "DEFUSE", "UNLOCK", "FINAL", "OVER")
# 倒數從 EXPLORE 一直跑到 FINAL（3.1 其他規則）
COUNTING = frozenset({EXPLORE, SYNC, DEFUSE, UNLOCK, FINAL})

# PROTOCOL 第 3 節：模組代號與 bit
MODULE_BITS = {"BUTTON": 0, "MORSE": 1, "SYNC": 2, "WIRES": 3}
# PROTOCOL 3.2：不是模組、不佔 bit 的事件代號
EVENTS = frozenset({"TRAP", "UNLOCK", "FINAL"})
# 誰會回報哪個模組／事件（PROTOCOL 第 3 節、3.2）。SYNC 由樹莓派自己判斷，沒有人會送
EVENT_FROM = {"BUTTON": ARDUINO, "MORSE": ARDUINO, "WIRES": ARDUINO, "FINAL": ARDUINO,
              "TRAP": PC, "UNLOCK": PC}

# PROTOCOL 4.3：UDP 上的 GAME_OVER 連送 3 次
GAME_OVER_REPEAT_PC = 3


@dataclass(frozen=True)
class Outbound:
    dest: str  # PC／ARDUINO／MAX78000
    line: str  # 含結尾 \n


@dataclass(frozen=True)
class GameConfig:
    time_limit_sec: int = 300
    max_strikes: int = 3
    state_interval_ms: int = 200          # 對 PC 送 STATE 的週期
    arduino_state_interval_ms: int = 1000  # 對 Arduino 送 STATE 的週期
    morse: bool = True                     # features.morse：12/3 砍摩斯碼時設 false
    debug: bool = False                    # --debug：接受 DEBUG,START／DEBUG,RESET（不在協定裡）

    @classmethod
    def from_config(cls, cfg: dict, debug: bool = False) -> GameConfig:
        g = cfg.get("game") or {}
        f = cfg.get("features") or {}
        return cls(
            time_limit_sec=int(g.get("time_limit_sec", 300)),
            max_strikes=int(g.get("max_strikes", 3)),
            state_interval_ms=int(g.get("state_interval_ms", 200)),
            arduino_state_interval_ms=int(g.get("arduino_state_interval_ms", 1000)),
            morse=bool(f.get("morse", True)),
            debug=debug,
        )

    @property
    def enabled_mask(self) -> int:
        """全部啟用 15；沒有摩斯碼 13（PROTOCOL 第 3 節）。"""
        mask = sum(1 << b for b in MODULE_BITS.values())
        if not self.morse:
            mask &= ~(1 << MODULE_BITS["MORSE"])
        return mask


class SeqTracker:
    """依來源分開記錄處理過的 seq（PROTOCOL 4.4）。

    重複收到同一個 seq 時只回 ACK、不重複計算（UDP 重送、或封包重複送達時）。
    每個來源只留最近 keep 個：Arduino 的 seq 是 uint16，繞回後舊編號會再出現。
    """

    def __init__(self, keep: int = 64) -> None:
        self._keep = keep
        self._seen: dict[str, tuple[deque[int], set[int]]] = {}

    def check_and_add(self, source: str, seq: int) -> bool:
        """第一次看到回傳 True（要處理）；看過了回傳 False（只回 ACK）。"""
        order, seen = self._seen.setdefault(source, (deque(), set()))
        if seq in seen:
            return False
        order.append(seq)
        seen.add(seq)
        if len(order) > self._keep:
            seen.discard(order.popleft())
        return True

    def clear(self, source: str | None = None) -> None:
        if source is None:
            self._seen.clear()
        else:
            self._seen.pop(source, None)


class Game:
    def __init__(self, cfg: GameConfig | None = None) -> None:
        self.cfg = cfg or GameConfig()
        self.pc_ready = False        # 收過 PC 的 HELLO（知道 PC 的位址）
        self.arduino_ready = False   # 序列埠握手完成
        self.seqs = SeqTracker()
        self._next_state = {PC: 0.0, ARDUINO: 0.0}
        self._last_tick: float | None = None
        self._reset_round()

    # --- 這一局的狀態 ---

    def _reset_round(self) -> None:
        self.stage = IDLE
        self.remaining_ms = self.cfg.time_limit_sec * 1000.0
        self.strikes = 0
        self.solved_mask = 0
        self.pos = (0, 0)  # IDLE 固定送 0,0（PROTOCOL 4.3）；③ 起由 mapgen 決定起點
        self.result: tuple[str, str] | None = None  # (WIN／LOSE, 原因)
        # 開局資料：開局時送出，遊戲中收到 HELLO 時照原樣補送（PROTOCOL 4.1、4.2）
        self.setup_lines: list[str] = []

    @property
    def remaining_sec(self) -> int:
        """STATE 用的剩餘秒數：無條件進位，倒數到 0 的那一刻才送 0。"""
        return max(0, math.ceil(self.remaining_ms / 1000.0 - 1e-9))

    def state_line(self) -> str:
        x, y = self.pos
        return format_msg("STATE", self.remaining_sec, self.strikes, self.solved_mask,
                          self.stage, x, y)

    # --- 給 server.py 呼叫的三個入口 ---

    def on_link(self, source: str, ready: bool, now: float) -> list[Outbound]:
        """序列埠握手完成（ready=True）或斷線（ready=False）。"""
        out = self._advance(now)
        if source != ARDUINO:
            return out
        self.arduino_ready = ready
        log.info("Arduino %s", "已連上" if ready else "斷線")
        if not ready:
            return out
        # 開埠時 Arduino 會重開機：清掉它的 seq 紀錄，馬上送一次 STATE；遊戲中就補送整局
        self.seqs.clear(ARDUINO)
        self._next_state[ARDUINO] = now
        if self.stage != IDLE:
            out += self._resync(ARDUINO)
        return out

    def handle(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """處理一則已解析的訊息。參數格式不對時丟 ProtocolError，server.py 會回 ERR。"""
        # 先把倒數走到現在：事件發生在兩次 tick 之間時，剩餘秒數才準
        # （例如第 3 次失誤結束遊戲時，STATE 停住的秒數）。時間剛好到了就先結束這局
        out = self._advance(now)
        cmd = msg.cmd

        if cmd == "HELLO":
            return out + self._on_hello(source, now)
        if cmd == "ERR":
            # PROTOCOL 第 2 節：收到 ERR 只記 log，不回 ERR
            log.warning("%s 回報看不懂：%s", source, ",".join(msg.args))
            return out
        if cmd == "ACK":
            return out  # 樹莓派不送帶 seq 的事件，ACK,HELLO 由 links.py 處理
        if cmd in ("SOLVED", "FAIL"):
            return out + self._on_event(source, msg, now)
        if cmd == "DEBUG":
            return out + self._on_debug(source, msg, now)

        # DIR、POT、LEVER、KW……③④ 才做；PROTOCOL 3.1「不在目前階段的輸入一律忽略」
        log.debug("（還沒實作／這個階段忽略）%s：%s", source, msg)
        return out

    def tick(self, now: float) -> list[Outbound]:
        """主迴圈每 20 ms 呼叫一次：倒數、定時廣播 STATE。"""
        out = self._advance(now)

        # PROTOCOL 4.3：握手後就一直廣播，IDLE、OVER 也照送
        for dest, ready, interval in (
            (PC, self.pc_ready, self.cfg.state_interval_ms),
            (ARDUINO, self.arduino_ready, self.cfg.arduino_state_interval_ms),
        ):
            if ready and now >= self._next_state[dest]:
                out.append(Outbound(dest, self.state_line()))
                self._next_state[dest] = now + interval / 1000.0
        return out

    def _advance(self, now: float) -> list[Outbound]:
        """倒數走到 now；歸零就 GAME_OVER,LOSE,TIME。"""
        out: list[Outbound] = []
        if self._last_tick is not None and self.stage in COUNTING:
            self.remaining_ms -= max(0.0, now - self._last_tick) * 1000.0
            if self.remaining_ms <= 0:
                self.remaining_ms = 0
                out += self._game_over("LOSE", "TIME", now)
        if self._last_tick is None or now > self._last_tick:
            self._last_tick = now
        return out

    # --- HELLO（PROTOCOL 4.1） ---

    def _on_hello(self, source: str, now: float) -> list[Outbound]:
        if source not in (PC, ARDUINO):
            return []
        self.seqs.clear(source)  # 對方可能剛重新啟動，seq 從頭算
        out = [Outbound(source, format_msg("ACK", "HELLO"))]
        if source == PC:
            if not self.pc_ready:
                log.info("PC 已連上")
            self.pc_ready = True
        self._next_state[source] = now  # 下一次 tick 就送 STATE
        if self.stage != IDLE:
            out += self._resync(source)  # IDLE 時只回 ACK（還沒有這一局的資料）
        return out

    def _resync(self, dest: str) -> list[Outbound]:
        """補送整局資料：開局資料、STAGE、STATE；OVER 時最後再送 GAME_OVER。"""
        log.info("補送整局資料給 %s（階段 %s）", dest, self.stage)
        out = [Outbound(dest, line) for line in self.setup_lines]
        out.append(Outbound(dest, format_msg("STAGE", self.stage)))
        out.append(Outbound(dest, self.state_line()))
        if self.stage == OVER and self.result is not None:
            out += self._game_over_lines(dest)
        return out

    # --- SOLVED／FAIL（PROTOCOL 4.4） ---

    def _on_event(self, source: str, msg: Message, now: float) -> list[Outbound]:
        if len(msg.args) != 2:
            raise ProtocolError(f"{msg.cmd} 要 2 個參數：<seq>,<模組或事件>")
        seq = msg.arg_int(0)
        if seq < 0:
            raise ProtocolError("seq 不能是負數")
        name = msg.args[1]
        if name not in MODULE_BITS and name not in EVENTS:
            raise ProtocolError(f"不認得的模組或事件：{name}")

        out = [Outbound(source, format_msg("ACK", seq))]  # 不管有沒有處理都回 ACK
        if not self.seqs.check_and_add(source, seq):
            log.info("%s 重送了 %s,%d,%s，只回 ACK", source, msg.cmd, seq, name)
            return out

        if EVENT_FROM.get(name) != source:
            log.warning("%s 不該由 %s 回報（%s,%d,%s），忽略", name, source, msg.cmd, seq, name)
            return out
        if name in ("BUTTON", "MORSE"):
            out += self._on_module(msg.cmd, name, now)
        else:
            # WIRES、SYNC、TRAP、UNLOCK、FINAL：③⑤ 才做。現在不會進到那些階段，
            # 照 PROTOCOL 3.1「不在目前階段的輸入一律忽略」
            log.info("（還沒實作）%s 的 %s,%s：只回 ACK", source, msg.cmd, name)
        return out

    def _on_module(self, cmd: str, name: str, now: float) -> list[Outbound]:
        bit = 1 << MODULE_BITS[name]
        if self.stage != EXPLORE:
            log.info("%s,%s 不在 EXPLORE（現在 %s），忽略", cmd, name, self.stage)
            return []
        if not self.cfg.enabled_mask & bit:
            log.info("%s 這局沒有啟用，忽略 %s", name, cmd)
            return []
        if self.solved_mask & bit:
            log.info("%s 已經解除，忽略 %s", name, cmd)  # Arduino 照理會自己鎖住
            return []
        if cmd == "SOLVED":
            self.solved_mask |= bit
            log.info("%s 解除（solved_mask=%d）", name, self.solved_mask)
            # TODO(⑤)：啟用的都解除、而且平台停在 E、沒有在移動 → STAGE,SYNC（PROTOCOL 3.1）
            return []
        return self._strike(name, now)

    def _strike(self, why: str, now: float) -> list[Outbound]:
        self.strikes += 1
        log.info("失誤 %d／%d（%s）", self.strikes, self.cfg.max_strikes, why)
        # PC 從 STATE 的失誤數變化觸發手把震動（PROTOCOL 4.3），不另外送
        out = [Outbound(ARDUINO, format_msg("STRIKE", self.strikes))]
        if self.strikes >= self.cfg.max_strikes:
            out += self._game_over("LOSE", "STRIKES", now)
        return out

    # --- 開局與結束 ---

    def _start(self, now: float) -> list[Outbound]:
        self._reset_round()
        self.seqs.clear()  # 新的一局，舊的 seq 紀錄不要沿用
        self.stage = EXPLORE
        self._last_tick = now
        # 開局資料（PROTOCOL 4.2）。② 只有 MODULES；
        # TODO(③⑤)：CFG,SERIAL → 各模組 CFG → MAP → POS 依序加在 MODULES 後面
        self.setup_lines = [format_msg("MODULES", self.cfg.enabled_mask)]
        log.info("開局：%d 秒、enabled_mask=%d", self.cfg.time_limit_sec, self.cfg.enabled_mask)
        out: list[Outbound] = []
        for dest in (PC, ARDUINO):
            out += [Outbound(dest, line) for line in self.setup_lines]
            out.append(Outbound(dest, format_msg("GAME_START", self.cfg.time_limit_sec)))
            self._next_state[dest] = now  # 下一次 tick 就送 STATE
        return out

    def _game_over(self, result: str, reason: str, now: float) -> list[Outbound]:
        if self.stage == OVER:
            return []
        self.stage = OVER
        self.result = (result, reason)
        log.info("遊戲結束：%s（%s），剩 %d 秒、失誤 %d", result, reason,
                 self.remaining_sec, self.strikes)
        out: list[Outbound] = []
        for dest in (PC, ARDUINO):
            out += self._game_over_lines(dest)
            self._next_state[dest] = now
        return out

    def _game_over_lines(self, dest: str) -> list[Outbound]:
        assert self.result is not None
        line = format_msg("GAME_OVER", *self.result)
        times = GAME_OVER_REPEAT_PC if dest == PC else 1
        return [Outbound(dest, line)] * times

    # --- 除錯指令（只在 --debug；不在 PROTOCOL 裡） ---

    def _on_debug(self, source: str, msg: Message, now: float) -> list[Outbound]:
        if not self.cfg.debug:
            log.warning("收到 %s，但伺服器沒有加 --debug，忽略", msg)
            return []
        action = msg.args[0] if msg.args else ""
        if action == "START":
            if self.stage not in (IDLE, OVER):
                log.warning("遊戲進行中（%s），DEBUG,START 忽略；要重來先送 DEBUG,RESET", self.stage)
                return []
            log.info("DEBUG,START（%s）", source)
            return self._start(now)
        if action == "RESET":
            log.info("DEBUG,RESET（%s）：回到 IDLE", source)
            self._reset_round()
            self._next_state = {PC: now, ARDUINO: now}
            return []
        raise ProtocolError("DEBUG 只有 START、RESET")
