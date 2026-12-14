"""遊戲狀態機。

這裡只有邏輯，不碰網路和序列埠：
- 輸入：誰送了什麼（handle）、連線狀態（on_link）、現在幾點（tick）
- 輸出：要送什麼給誰（Outbound 清單），由 server.py 交給各連線送出

所以可以直接用 pytest 測，也能在 PC 上跑。時間一律用 time.monotonic() 的秒數，
由呼叫端傳進來（測試時可以直接給假的時間）。

開發順序（各步驟對應的分支和 PR 見 rpi-server/README.md「開發順序」）：
  ① 握手
  ② 倒數、STATE、STRIKE、seq 去重與 ACK、GAME_OVER、HELLO 後補送
  v0.4 Unity 的 START／RESET、seq 新規則、尖刺球 FAIL,TRAP＋冷卻、LEVER／POT 快取清除
  ③ 隨機地圖（mapgen）、MAP／POS、DIR 移動平台
  ⑤a 出題（puzzles：CFG,SERIAL／BUTTON／MORSE／SYNC／WIRES）、進 SYNC 的三個條件
  ④ 同步鎖：POT／LEVER 轉送與重送、對準維持 1.5 秒 → STAGE,DEFUSE
  ⑤ 拔線（SOLVED／FAIL,WIRES）、結尾（features.finale：UNLOCK、FINAL）、勝利
  v0.5 Arduino 卡住的探測在 links.py，這裡不用改

協定以 protocol/PROTOCOL.md（v0.5）為準，各段註解標了對應的節。
"""

from __future__ import annotations

import logging
import math
import random
from collections import deque
from dataclasses import dataclass

from . import mapgen, puzzles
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
# PROTOCOL 4.4 的表：哪些（指令, 模組或事件）組合有意義、由哪一端送。
# 不在表裡的組合（例如 SOLVED,TRAP、FAIL,UNLOCK、任何一端送的 SYNC），
# 或從不對的那一端送來的，只回 ACK、不處理
EVENT_FROM = {
    ("SOLVED", "BUTTON"): ARDUINO, ("FAIL", "BUTTON"): ARDUINO,
    ("SOLVED", "MORSE"): ARDUINO, ("FAIL", "MORSE"): ARDUINO,
    ("SOLVED", "WIRES"): ARDUINO, ("FAIL", "WIRES"): ARDUINO,
    ("FAIL", "TRAP"): PC,         # 被尖刺球撞到（4.5）
    ("SOLVED", "UNLOCK"): PC,     # VR 拉下拉桿（結尾）
    ("SOLVED", "FINAL"): ARDUINO,  # 拆彈鑰匙 OFF → ON（結尾）
}

# PROTOCOL 3.1：進 SYNC 前要解除的模組（只算這局有啟用的）
MODULES_BEFORE_SYNC = (1 << MODULE_BITS["BUTTON"]) | (1 << MODULE_BITS["MORSE"])

# PROTOCOL 4.5：平台的方向輸入來源（features.platform_input）
PLATFORM_INPUTS = ("buttons", "voice")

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
    morse: bool = False                    # features.morse：12/8 砍摩斯碼，Arduino 沒有這個模組；沒寫也當 false
    finale: bool = False                   # features.finale：拔對線後進結尾（UNLOCK、FINAL）；false 直接贏
    trap_cooldown_ms: int = 2000           # trap.cooldown_ms：FAIL,TRAP 算失誤後多久內不再算（4.5）
    move_time_ms: int = 1000               # game.move_time_ms：平台移一格要多久，這段時間內忽略新的方向（4.5）
    platform_input: str = "buttons"        # features.platform_input：buttons（DIR）；voice（MAX78000 語音 KW）未實作
    sync_tolerance_steps: float = 0.5      # sync.tolerance_steps：同步鎖目標 ± 幾格（刻度 0–9）算對準（4.6）
    sync_hold_ms: int = 1500               # sync.hold_ms：兩邊要一起對準維持多久（4.6）
    seed: int | None = None                # --seed：固定地圖的亂數種子（同一個種子、同樣的開局順序＝同樣的地圖）
    debug: bool = False                    # --debug：接受 DEBUG,START／DEBUG,RESET（不在協定裡）

    def __post_init__(self) -> None:
        if self.platform_input not in PLATFORM_INPUTS:
            raise ValueError(f"features.platform_input 只能是 {'／'.join(PLATFORM_INPUTS)}："
                             f"{self.platform_input!r}")

    @classmethod
    def from_config(cls, cfg: dict, debug: bool = False, seed: int | None = None) -> GameConfig:
        g = cfg.get("game") or {}
        f = cfg.get("features") or {}
        t = cfg.get("trap") or {}
        sy = cfg.get("sync") or {}
        return cls(
            time_limit_sec=int(g.get("time_limit_sec", 300)),
            max_strikes=int(g.get("max_strikes", 3)),
            state_interval_ms=int(g.get("state_interval_ms", 200)),
            arduino_state_interval_ms=int(g.get("arduino_state_interval_ms", 1000)),
            morse=bool(f.get("morse", False)),  # 漏寫時開著會送 MODULES,15，永遠進不了 SYNC
            finale=bool(f.get("finale", False)),
            trap_cooldown_ms=int(t.get("cooldown_ms", 2000)),
            move_time_ms=int(g.get("move_time_ms", 1000)),
            platform_input=str(f.get("platform_input", "buttons")),
            sync_tolerance_steps=float(sy.get("tolerance_steps", 0.5)),
            sync_hold_ms=int(sy.get("hold_ms", 1500)),
            seed=seed,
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
    開新局不清；Arduino 的紀錄在收到 Arduino 的 HELLO（或重新開埠）時清，
    PC 的紀錄不清（Unity 的 seq 從啟動時的 Unix 毫秒開始，只增不減）。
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
        # 開這局的那個 START 的 seq（PROTOCOL 4.4、4.8）。PC 送來的事件、START、RESET 比它小
        # 就是上一局（或更早）送的，只回 ACK。剛開機、還沒開過局時是 None（不比）。
        # 跨局保留，RESET 也不清
        self.start_seq: int | None = None
        # 同步鎖的快取（PROTOCOL 4.6）：上次轉送給 Arduino 的 LEVER、最新的 POT。
        # 清除的時機：Arduino 的 HELLO（或重新開埠）、開新局、RESET
        self.last_lever_sent: int | None = None
        self.latest_pot: int | None = None
        self._next_state = {PC: 0.0, ARDUINO: 0.0}
        self._last_tick: float | None = None
        # 地圖用的亂數。--seed 時每次開局依序抽，同一個種子、同樣的開局順序就是同樣的地圖
        self.rng = random.Random(self.cfg.seed)
        self._reset_round()

    # --- 這一局的狀態 ---

    def _reset_round(self) -> None:
        self.stage = IDLE
        self.remaining_ms = self.cfg.time_limit_sec * 1000.0
        self.strikes = 0
        self.solved_mask = 0
        self.pos = (0, 0)  # IDLE 固定送 0,0（PROTOCOL 4.3）；開局後是 mapgen 的起點
        self.gmap: mapgen.GameMap | None = None  # 這一局的地圖（開局時產生）
        self.puzzle: puzzles.Puzzle | None = None  # 這一局的題目（序號、各模組答案）
        self.move_until = 0.0  # 平台移動到這個時間才抵達；之前收到的方向一律忽略（4.5）
        self.result: tuple[str, str] | None = None  # (WIN／LOSE, 原因)
        # 上一次算失誤的 FAIL,TRAP 是什麼時候（PROTOCOL 4.5 的冷卻）；新的一局、RESET 歸零
        self.last_trap_strike: float | None = None
        # 同步鎖（PROTOCOL 4.6）：VR 拉桿最後收到的值（判定用；Arduino 重開不影響，所以不放在
        # _clear_sync_cache 裡），以及兩邊從什麼時候開始一起對準（沒對準是 None）
        self.latest_lever: int | None = None
        self.sync_hold_since: float | None = None
        # 開局資料（POS 以外）：開局時送出，遊戲中收到 HELLO 時照原樣補送（PROTOCOL 4.1、4.2）。
        # POS 不放這裡：補送時要送平台「現在」的位置，見 _setup_out()
        self.setup_lines: list[str] = []

    def _clear_sync_cache(self) -> None:
        """清掉 LEVER／POT 的快取（PROTOCOL 4.6）：收到 Arduino 的 HELLO、開新局、RESET 時。
        旋鈕的值沒了，對準計時也要重來。"""
        self.last_lever_sent = None
        self.latest_pot = None
        self.sync_hold_since = None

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
        # 開埠時 Arduino 會重開機（跟收到它的 HELLO 一樣）：清掉它的 seq 紀錄和
        # LEVER／POT 快取，馬上送一次 STATE；遊戲中就補送整局
        self.seqs.clear(ARDUINO)
        self._clear_sync_cache()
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
        if cmd in ("START", "RESET"):
            return out + self._on_start_reset(source, msg, now)
        if cmd == "DEBUG":
            return out + self._on_debug(source, msg, now)
        if cmd == "DIR":
            return out + self._on_dir(source, msg, now)
        if cmd == "KW":
            # MAX78000 語音控制平台（PROTOCOL 4.5 的 KW）12/8 砍掉、未實作：收到只記 log
            log.debug("（KW 未實作，忽略）%s：%s", source, msg)
            return out

        if cmd == "POT":
            return out + self._on_pot(source, msg, now)
        if cmd == "LEVER":
            return out + self._on_lever(source, msg, now)

        log.debug("（不認得／這個階段忽略）%s：%s", source, msg)
        return out

    def tick(self, now: float) -> list[Outbound]:
        """主迴圈每 20 ms 呼叫一次：倒數、定時廣播 STATE。"""
        out = self._advance(now)

        # 平台移動結束時抵達 E、模組也都解完 → 進 SYNC（PROTOCOL 3.1）
        out += self._check_sync(now)
        # 同步鎖：兩邊對準維持夠久 → DEFUSE（PROTOCOL 4.6）
        out += self._check_sync_lock(now)

        # PROTOCOL 4.3：握手後就一直廣播，IDLE、OVER 也照送
        for dest, ready, interval in (
            (PC, self.pc_ready, self.cfg.state_interval_ms),
            (ARDUINO, self.arduino_ready, self.cfg.arduino_state_interval_ms),
        ):
            if ready and now >= self._next_state[dest]:
                out.append(Outbound(dest, self.state_line()))
                self._next_state[dest] = now + interval / 1000.0
                # PROTOCOL 4.3、4.6：SYNC 時每次送 STATE 給 PC，後面接著重送最新的 POT
                # （UDP 會掉包；旋鈕停住時 Arduino 不再送，靠這裡在 200 ms 內補上）
                if dest == PC and self.stage == SYNC and self.latest_pot is not None:
                    out.append(Outbound(PC, format_msg("POT", self.latest_pot)))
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
        if source == ARDUINO:
            # Arduino 重開後 seq 從頭算；LEVER 要重新轉過去，SG90 才不會停在開機位置
            self.seqs.clear(ARDUINO)
            self._clear_sync_cache()
        # PC 的 HELLO 不清 PC 的 seq 紀錄，也不清 start_seq（4.1）：Unity 送 HELLO 的時機很多，
        # 清掉的話上一局晚到的事件就認不出來；Unity 的 seq 重開後一定比重開前大，不用清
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
        out = self._setup_out(dest)
        out.append(Outbound(dest, format_msg("STAGE", self.stage)))
        out.append(Outbound(dest, self.state_line()))
        if self.stage == OVER and self.result is not None:
            out += self._game_over_lines(dest)
        return out

    # --- SOLVED／FAIL（PROTOCOL 4.4） ---

    @staticmethod
    def _seq_arg(msg: Message, index: int) -> int:
        """seq 只收 0–9 組成的整數（Unity 是 64-bit 的 Unix 毫秒，Python 的 int 放得下）。"""
        s = msg.args[index]
        if not (s.isascii() and s.isdigit()):
            raise ProtocolError(f"{msg.cmd} 的 seq 要是非負整數：{s}")
        return int(s)

    def _pc_stale(self, seq: int) -> bool:
        """PC 送來的 seq 比這局 START 小：上一局（或更早）送的（PROTOCOL 4.4）。"""
        return self.start_seq is not None and seq < self.start_seq

    def _on_event(self, source: str, msg: Message, now: float) -> list[Outbound]:
        if len(msg.args) != 2:
            raise ProtocolError(f"{msg.cmd} 要 2 個參數：<seq>,<模組或事件>")
        seq = self._seq_arg(msg, 0)
        name = msg.args[1]
        if name not in MODULE_BITS and name not in EVENTS:
            raise ProtocolError(f"不認得的模組或事件：{name}")

        out = [Outbound(source, format_msg("ACK", seq))]  # 不管有沒有處理都回 ACK
        if source == PC and self._pc_stale(seq):
            log.info("PC 的 %s,%d,%s 比這局 START（%d）舊，是上一局的，只回 ACK",
                     msg.cmd, seq, name, self.start_seq)
            return out
        if not self.seqs.check_and_add(source, seq):
            log.info("%s 重送了 %s,%d,%s，只回 ACK", source, msg.cmd, seq, name)
            return out

        if EVENT_FROM.get((msg.cmd, name)) != source:
            log.warning("%s,%s 不該由 %s 回報（seq %d），忽略", msg.cmd, name, source, seq)
            return out
        if name in ("BUTTON", "MORSE"):
            out += self._on_module(msg.cmd, name, now)
        elif name == "TRAP":
            out += self._on_trap(now)
        elif name == "WIRES":
            out += self._on_wires(msg.cmd, now)
        else:  # UNLOCK（PC）、FINAL（Arduino），都只有 SOLVED
            out += self._on_finale_step(name, now)
        return out

    def _on_trap(self, now: float) -> list[Outbound]:
        """FAIL,TRAP（PROTOCOL 4.5）：只在 EXPLORE 算，距離上一次算失誤的超過冷卻時間才算。
        平台不退回、不送 POS。"""
        if self.stage != EXPLORE:
            log.info("FAIL,TRAP 不在 EXPLORE（現在 %s），忽略", self.stage)
            return []
        cooldown = self.cfg.trap_cooldown_ms / 1000.0
        if self.last_trap_strike is not None and now - self.last_trap_strike < cooldown:
            log.info("FAIL,TRAP 距離上一次 %.2f 秒，還在冷卻（%d ms），忽略",
                     now - self.last_trap_strike, self.cfg.trap_cooldown_ms)
            return []
        self.last_trap_strike = now
        return self._strike("TRAP", now)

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
            return self._check_sync(now)  # 平台本來就停在 E：解除最後一個模組時馬上進 SYNC
        return self._strike(name, now)

    # --- 拔線、結尾、勝利（PROTOCOL 3.1、4.4 的表） ---

    def _on_wires(self, cmd: str, now: float) -> list[Outbound]:
        """SOLVED／FAIL,WIRES（Arduino 判的，PROTOCOL 4.4）：只在 DEFUSE 算。
        拔對：記入 solved_mask；結尾開著進 UNLOCK，關著直接 GAME_OVER,WIN,DEFUSED。
        拔錯：直接爆炸 GAME_OVER,LOSE,WIRE（不是失誤，不看失誤數）。"""
        if self.stage != DEFUSE:
            # 3.1：EXPLORE 拔線之類的一律忽略、不算失誤（Arduino 照理只在 DEFUSE 才判）
            log.info("%s,WIRES 不在 DEFUSE（現在 %s），忽略", cmd, self.stage)
            return []
        if cmd == "FAIL":
            log.info("拔錯線：爆炸")
            return self._game_over("LOSE", "WIRE", now)
        self.solved_mask |= 1 << MODULE_BITS["WIRES"]
        log.info("拔對線（solved_mask=%d）", self.solved_mask)
        if not self.cfg.finale:
            # 3.1：結尾關掉時拔對線直接贏，倒數停在這一刻
            return self._game_over("WIN", "DEFUSED", now)
        return self._enter(UNLOCK, "等 VR 拉下出口拉桿", now)

    def _on_finale_step(self, name: str, now: float) -> list[Outbound]:
        """結尾（PROTOCOL 3.1、4.4）：SOLVED,UNLOCK（PC，VR 拉下拉桿）只在 UNLOCK 算 → FINAL；
        SOLVED,FINAL（Arduino，鑰匙 OFF → ON）只在 FINAL 算 → GAME_OVER,WIN,DEFUSED。
        features.finale 關掉時不會進到這兩個階段，送來也一律忽略。"""
        need = UNLOCK if name == "UNLOCK" else FINAL
        if self.stage != need:
            log.info("SOLVED,%s 只在 %s 算（現在 %s），忽略", name, need, self.stage)
            return []
        if name == "UNLOCK":
            return self._enter(FINAL, "Arduino 解鎖鑰匙盒、等拆彈鑰匙轉到 ON", now)
        log.info("拆彈鑰匙轉到 ON")
        return self._game_over("WIN", "DEFUSED", now)

    def _enter(self, stage: str, what: str, now: float) -> list[Outbound]:
        """進入下一個階段，送 STAGE 給兩端（倒數照跑，3.1）。"""
        self.stage = stage
        log.info("進入 %s：%s（剩 %d 秒）", stage, what, self.remaining_sec)
        line = format_msg("STAGE", stage)
        return [Outbound(PC, line), Outbound(ARDUINO, line)]

    def _check_sync(self, now: float) -> list[Outbound]:
        """進入 SYNC 的三個條件同時成立才送 STAGE,SYNC（PROTOCOL 3.1）：
        ① 啟用的 BUTTON、MORSE 都已解除 ② 平台在出口 E ③ 平台沒有在移動（move_time_ms 已結束）。
        平台剛移進 E：等移動時間結束（tick 時）才送；平台本來就停在 E：解除最後一個模組時馬上送。
        進 SYNC 後方向鈕、按鈕、FAIL,TRAP 都只在 EXPLORE 算，所以自然就沒反應。"""
        if self.stage != EXPLORE or self.gmap is None:
            return []
        need = self.cfg.enabled_mask & MODULES_BEFORE_SYNC
        if (self.solved_mask & need) != need:
            return []
        if self.pos != self.gmap.exit or now < self.move_until:
            return []
        self.stage = SYNC
        log.info("模組都解除、平台停在出口 %s：進入 SYNC（剩 %d 秒）", self.pos, self.remaining_sec)
        self.sync_hold_since = None
        line = format_msg("STAGE", SYNC)
        return [Outbound(PC, line), Outbound(ARDUINO, line)]

    # --- 同步鎖（PROTOCOL 4.6） ---

    @staticmethod
    def _value_arg(msg: Message) -> int:
        """POT／LEVER 的值：1 個參數、0–100 的整數。"""
        if len(msg.args) != 1 or not (msg.args[0].isascii() and msg.args[0].isdigit()):
            raise ProtocolError(f"{msg.cmd} 要 1 個參數：0–100 的整數")
        v = int(msg.args[0])
        if v > 100:
            raise ProtocolError(f"{msg.cmd} 的值要在 0–100：{v}")
        return v

    def _on_pot(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """POT（Arduino 的同步鎖旋鈕）：只在 SYNC；收到就立刻轉給 PC，記成「最新的 POT」。"""
        v = self._value_arg(msg)
        if source != ARDUINO:
            log.warning("POT 只收 Arduino 送的，%s 送的 %s 忽略", source, msg)
            return []
        if self.stage != SYNC:
            log.debug("POT 不在 SYNC（現在 %s），忽略", self.stage)
            return []
        self.latest_pot = v
        return [Outbound(PC, format_msg("POT", v))] + self._check_sync_lock(now)

    def _on_lever(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """LEVER（VR 拉桿）：只在 SYNC；跟上次轉送給 Arduino 的值不同（或還沒轉送過）才轉送。
        Unity 沒變化時每 200 ms 重送一次，Serial 不會掉包，所以不用每次都轉。"""
        v = self._value_arg(msg)
        if source != PC:
            log.warning("LEVER 只收 PC 送的，%s 送的 %s 忽略", source, msg)
            return []
        if self.stage != SYNC:
            log.debug("LEVER 不在 SYNC（現在 %s），忽略", self.stage)
            return []
        self.latest_lever = v
        out: list[Outbound] = []
        if v != self.last_lever_sent:
            out.append(Outbound(ARDUINO, format_msg("LEVER", v)))
            self.last_lever_sent = v
        return out + self._check_sync_lock(now)

    def _on_target(self, value: int | None, target: int) -> bool:
        """0–100 的值換成刻度（× 9 / 100），在目標 ± tolerance_steps 格以內就算對準。
        用整數比較：|9v − 100t| ≤ 100 × 容許格數（預設 0.5 格＝±50，約 ±5.6）。"""
        if value is None:
            return False
        return abs(value * 9 - target * 100) <= self.cfg.sync_tolerance_steps * 100 + 1e-9

    def _check_sync_lock(self, now: float) -> list[Outbound]:
        """兩邊都對準、而且一起維持 sync.hold_ms → SYNC 記入 solved_mask、STAGE,DEFUSE（4.6）。
        任一邊離開範圍（或旋鈕的值被清掉）計時就重來。沒對準不算失誤。"""
        if self.stage != SYNC or self.puzzle is None:
            return []
        on = (self._on_target(self.latest_pot, self.puzzle.sync_knob)
              and self._on_target(self.latest_lever, self.puzzle.sync_lever))
        if not on:
            if self.sync_hold_since is not None:
                log.info("同步鎖離開範圍（旋鈕 %s、拉桿 %s），計時重來", self.latest_pot, self.latest_lever)
            self.sync_hold_since = None
            return []
        if self.sync_hold_since is None:
            self.sync_hold_since = now
            log.info("同步鎖兩邊都對準（旋鈕 %s → 目標 %d、拉桿 %s → 目標 %d），開始計時",
                     self.latest_pot, self.puzzle.sync_knob,
                     self.latest_lever, self.puzzle.sync_lever)
        if now - self.sync_hold_since < self.cfg.sync_hold_ms / 1000.0 - 1e-9:
            return []
        self.solved_mask |= 1 << MODULE_BITS["SYNC"]
        self.stage = DEFUSE
        log.info("同步鎖解開（solved_mask=%d）：進入 DEFUSE（剩 %d 秒）", self.solved_mask,
                 self.remaining_sec)
        line = format_msg("STAGE", DEFUSE)  # 之後拔線：_on_wires
        return [Outbound(PC, line), Outbound(ARDUINO, line)]

    def _strike(self, why: str, now: float) -> list[Outbound]:
        self.strikes += 1
        log.info("失誤 %d／%d（%s）", self.strikes, self.cfg.max_strikes, why)
        # PC 從 STATE 的失誤數變化觸發手把震動（PROTOCOL 4.3），不另外送
        out = [Outbound(ARDUINO, format_msg("STRIKE", self.strikes))]
        if self.strikes >= self.cfg.max_strikes:
            out += self._game_over("LOSE", "STRIKES", now)
        return out

    # --- 平台移動（PROTOCOL 4.5） ---

    def _on_dir(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """DIR,<UP|DOWN|LEFT|RIGHT>（Arduino 的方向鈕）。"""
        if len(msg.args) != 1 or msg.args[0] not in mapgen.DIRS:
            raise ProtocolError("DIR 要 1 個參數：UP／DOWN／LEFT／RIGHT")
        direction = msg.args[0]
        if source != ARDUINO:
            log.warning("DIR 只收 Arduino 送的，%s 送的 %s 忽略", source, msg)
            return []
        if self.cfg.platform_input != "buttons":
            log.debug("platform_input 是 %s，方向鈕的 %s 忽略", self.cfg.platform_input, msg)
            return []
        return self._move(direction, now)

    def _move(self, direction: str, now: float) -> list[Outbound]:
        """移動平台：只在 EXPLORE；平台還在移動就忽略；撞牆不動、不送任何訊息；
        移動了就送 POS 給 PC 和 Arduino。尖刺球格跟一般格子一樣（PROTOCOL 4.5）。"""
        if self.stage != EXPLORE or self.gmap is None:
            log.debug("%s 不在 EXPLORE（現在 %s），忽略", direction, self.stage)
            return []
        if now < self.move_until:
            log.debug("平台還在移動（剩 %.2f 秒），%s 忽略", self.move_until - now, direction)
            return []
        r = mapgen.move(self.gmap, self.pos, direction)
        if not r.moved:
            log.info("平台在 %s 往 %s 撞牆，不動", self.pos, direction)
            return []
        self.pos = r.pos
        self.move_until = now + self.cfg.move_time_ms / 1000.0
        log.info("平台往 %s 移到 %s（%s）", direction, self.pos, self.gmap.cell(self.pos))
        # 抵達 E 的話，移動時間結束後由 tick 的 _check_sync 判斷要不要進 SYNC
        pos_line = self._pos_line()
        return [Outbound(PC, pos_line), Outbound(ARDUINO, pos_line)]

    @property
    def platform_moving(self) -> bool:
        """平台還在移動中（判斷進 SYNC 用；以最後一次 tick／事件的時間為準）。"""
        return self._last_tick is not None and self._last_tick < self.move_until

    def _pos_line(self) -> str:
        return format_msg("POS", *self.pos)

    def _setup_out(self, dest: str) -> list[Outbound]:
        """開局資料：MODULES → CFG,SERIAL → 各模組 CFG → MAP → POS（平台現在的位置）。"""
        lines = list(self.setup_lines)
        if self.gmap is not None:
            lines.append(self._pos_line())
        return [Outbound(dest, line) for line in lines]

    # --- 開局與重開（PROTOCOL 4.8） ---

    def _on_start_reset(self, source: str, msg: Message, now: float) -> list[Outbound]:
        """Unity 的 START,<seq>／RESET,<seq>。一定回 ACK（被忽略時也一樣）。"""
        if len(msg.args) != 1:
            raise ProtocolError(f"{msg.cmd} 要 1 個參數：<seq>")
        seq = self._seq_arg(msg, 0)
        out = [Outbound(source, format_msg("ACK", seq))]
        if source != PC:
            log.warning("%s 只收 PC 送的，%s 送的 %s 忽略", msg.cmd, source, msg)
            return out
        if not self.seqs.check_and_add(PC, seq):
            log.info("PC 重送了 %s,%d，只回 ACK", msg.cmd, seq)
            return out

        if msg.cmd == "START":
            # 等於也算舊的：start_seq 那一筆可能已經被擠出 seq 紀錄，不能再開一局
            if self.start_seq is not None and seq <= self.start_seq:
                log.info("START,%d 比這局 START（%d）舊，只回 ACK", seq, self.start_seq)
                return out
            if self.stage not in (IDLE, OVER):
                log.warning("遊戲進行中（%s），START,%d 忽略；要重來先送 RESET", self.stage, seq)
                return out
            self.start_seq = seq
            log.info("START,%d（PC）", seq)
            return out + self._start(now)

        # RESET
        if self._pc_stale(seq):
            log.info("RESET,%d 比這局 START（%d）舊，是上一局的，只回 ACK", seq, self.start_seq)
            return out
        if self.stage == IDLE:
            log.info("RESET,%d：已經在 IDLE，只回 ACK", seq)
            return out
        log.info("RESET,%d（PC）：結束這局（%s），回到 IDLE", seq, self.stage)
        return out + self._reset_to_idle(now)

    def _start(self, now: float) -> list[Outbound]:
        self._reset_round()  # 失誤、solved_mask、平台、尖刺球冷卻……都重來
        self._clear_sync_cache()
        # 開新局不清 seq 紀錄（PROTOCOL 4.4：上一局晚到或重送的事件才認得出來）
        self.stage = EXPLORE
        self._last_tick = now
        # 隨機地圖（PROTOCOL 4.2）：線索 1 按鈕、2 摩斯碼；砍掉摩斯碼時只放 1 個線索
        self.gmap = mapgen.generate(self.rng, n_clues=2 if self.cfg.morse else 1)
        self.pos = self.gmap.start
        self.move_until = now
        # 出題（manuals/puzzle-rules.md）：地圖之後才抽，同一個 --seed 的地圖不受出題影響
        self.puzzle = puzzles.generate(self.rng)
        # 開局資料（PROTOCOL 4.2）：MODULES → CFG,SERIAL → 各啟用模組的 CFG → MAP → POS
        self.setup_lines = [format_msg("MODULES", self.cfg.enabled_mask)]
        self.setup_lines += [format_msg("CFG", *args)
                             for args in self.puzzle.cfg_args(morse=self.cfg.morse)]
        self.setup_lines.append(
            format_msg("MAP", self.gmap.width, self.gmap.height, self.gmap.cells))
        log.info("開局：%d 秒、enabled_mask=%d、起點 %s、出口 %s\n%s", self.cfg.time_limit_sec,
                 self.cfg.enabled_mask, self.gmap.start, self.gmap.exit, self.gmap.render())
        log.info("這局的答案：%s", self.puzzle.describe())
        out: list[Outbound] = []
        for dest in (PC, ARDUINO):
            out += self._setup_out(dest)
            out.append(Outbound(dest, format_msg("GAME_START", self.cfg.time_limit_sec)))
            self._next_state[dest] = now  # 下一次 tick 就送 STATE
        return out

    def _reset_to_idle(self, now: float) -> list[Outbound]:
        """結束這局、回到 IDLE（PROTOCOL 4.8 RESET 第 1 點）：不送 GAME_OVER，
        改送 STAGE,IDLE，接著馬上送一次 IDLE 的 STATE，之後照常廣播。"""
        self._reset_round()  # 停止倒數，清掉失誤、solved_mask、平台、尖刺球冷卻
        self._clear_sync_cache()
        out: list[Outbound] = []
        intervals = {PC: self.cfg.state_interval_ms, ARDUINO: self.cfg.arduino_state_interval_ms}
        for dest in (PC, ARDUINO):
            out.append(Outbound(dest, format_msg("STAGE", IDLE)))
            out.append(Outbound(dest, self.state_line()))
            self._next_state[dest] = now + intervals[dest] / 1000.0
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
    # DEBUG,START／DEBUG,RESET 沒有 seq，不改 start_seq，也不經過 seq 去重。
    # 給 fake_arduino、fake_unity --remote 測試用；正式開局由 Unity 送 START（4.8）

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
            if self.stage == IDLE:
                return []
            log.info("DEBUG,RESET（%s）：回到 IDLE", source)
            return self._reset_to_idle(now)  # 跟 Unity 的 RESET 一樣送 STAGE,IDLE＋STATE
        raise ProtocolError("DEBUG 只有 START、RESET")
