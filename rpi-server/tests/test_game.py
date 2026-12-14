"""game.py 的單元測試：只有邏輯，時間用假的，不需要網路或硬體。"""

import dataclasses

import pytest

from crossdefuse.game import (ARDUINO, DEFUSE, EXPLORE, FINAL, IDLE, OVER, PC, SYNC, UNLOCK, Game,
                              GameConfig, Outbound, SeqTracker)
from crossdefuse.protocol import ProtocolError, parse_line


def msg(line):
    return parse_line(line)


def lines(out, dest=None):
    """把 Outbound 清單變成 [(目的地, 不含 \\n 的一行)]，或只取某個目的地的行。"""
    if dest is None:
        return [(o.dest, o.line.rstrip("\n")) for o in out]
    return [o.line.rstrip("\n") for o in out if o.dest == dest]


def connected(cfg=None, now=0.0):
    """PC 和 Arduino 都連上的 Game。沒給設定時用五個模組都開（摩斯碼開）的完整版，
    摩斯碼相關的規則才測得到；demo 設定（摩斯碼關、程式預設）另外測。"""
    g = Game(cfg or GameConfig(debug=True, morse=True))
    g.handle(PC, msg("HELLO"), now)
    g.on_link(ARDUINO, True, now)
    g.tick(now)  # 把握手後第一次的 STATE 送掉
    return g


def setup(g):
    """開局資料：MODULES → CFG,SERIAL → 各模組 CFG → MAP → POS（PROTOCOL 4.2）。"""
    m = g.gmap
    cfg = [",".join(map(str, ("CFG", *a))) for a in g.puzzle.cfg_args(morse=g.cfg.morse)]
    return [f"MODULES,{g.cfg.enabled_mask}", *cfg, m.to_map_line(), f"POS,{m.start[0]},{m.start[1]}"]


def xy(g):
    """STATE 結尾的平台座標。"""
    return f"{g.pos[0]},{g.pos[1]}"


# Unity 的 seq 從啟動時的 Unix 毫秒開始（PROTOCOL 4.4）；測試裡用小一點的數字比較好讀
START_SEQ = 1000


def started(cfg=None, now=0.0, start_seq=START_SEQ):
    """Unity 送 START 開好一局的 Game（PROTOCOL 4.8）。PC 之後的事件 seq 要比 start_seq 大。"""
    g = connected(cfg, now)
    g.handle(PC, msg(f"START,{start_seq}"), now)
    g.tick(now)
    return g


# --- 握手與 IDLE ---------------------------------------------------------------


def test_pc_hello_gets_ack_and_idle_state():
    g = Game()
    assert g.handle(PC, msg("HELLO"), 0.0) == [Outbound(PC, "ACK,HELLO\n")]
    # PROTOCOL 4.3：握手後就開始廣播，IDLE 送 STATE,<設定秒數>,0,0,IDLE,0,0
    assert lines(g.tick(0.0), PC) == ["STATE,300,0,0,IDLE,0,0"]


def test_no_state_before_handshake():
    g = Game()
    assert g.tick(0.0) == []
    assert g.tick(5.0) == []


def test_state_intervals_pc_200ms_arduino_1s():
    g = Game()
    g.handle(PC, msg("HELLO"), 0.0)
    g.on_link(ARDUINO, True, 0.0)
    pc = ard = 0
    t = 0.0
    while t < 2.0 - 1e-9:  # 2 秒，每 20 ms tick 一次
        out = g.tick(t)
        pc += len(lines(out, PC))
        ard += len(lines(out, ARDUINO))
        t += 0.02
    assert pc == 10   # 0, 0.2, …, 1.8
    assert ard == 2   # 0, 1.0


def test_idle_hello_only_acks():
    g = connected()
    assert lines(g.handle(PC, msg("HELLO"), 1.0)) == [(PC, "ACK,HELLO")]
    assert lines(g.handle(ARDUINO, msg("HELLO"), 1.0)) == [(ARDUINO, "ACK,HELLO")]


def test_err_is_not_answered():
    g = connected()
    assert g.handle(ARDUINO, msg("ERR,STATE,1"), 0.0) == []


# --- 開局與重開（PROTOCOL 4.8）-------------------------------------------------------


def test_start_sends_ack_modules_and_game_start_to_both():
    g = connected()
    out = g.handle(PC, msg("START,1000"), 1.0)
    assert lines(out, PC) == ["ACK,1000", *setup(g), "GAME_START,300"]
    assert lines(out, ARDUINO) == [*setup(g), "GAME_START,300"]
    assert g.stage == EXPLORE and g.start_seq == 1000
    # 開局後下一次 tick 立刻送 STATE（座標是起點）
    assert lines(g.tick(1.0), PC) == [f"STATE,300,0,0,EXPLORE,{xy(g)}"]


def test_start_works_without_debug_flag_and_with_unix_ms_seq():
    g = connected(GameConfig(debug=False))
    out = g.handle(PC, msg("START,1795680000123"), 0.0)  # Unity 真正的 seq 長這樣（64-bit）
    assert lines(out, PC)[:2] == ["ACK,1795680000123", "MODULES,13"]   # 程式預設摩斯碼關
    assert g.stage == EXPLORE


def test_start_while_playing_only_acks():
    g = started()
    out = g.handle(PC, msg("START,1001"), 1.0)
    assert lines(out) == [(PC, "ACK,1001")]
    assert g.stage == EXPLORE and g.start_seq == START_SEQ


def test_start_from_arduino_is_ignored():
    g = connected()
    assert lines(g.handle(ARDUINO, msg("START,5"), 0.0)) == [(ARDUINO, "ACK,5")]
    assert g.stage == IDLE and g.start_seq is None


def test_reset_sends_stage_idle_and_state_then_keeps_broadcasting():
    g = started(GameConfig(time_limit_sec=300))
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    out = g.handle(PC, msg("RESET,1001"), 2.0)
    # 不送 GAME_OVER；STAGE,IDLE 之後馬上送一次 IDLE 的 STATE
    assert lines(out) == [(PC, "ACK,1001"),
                          (PC, "STAGE,IDLE"), (PC, "STATE,300,0,0,IDLE,0,0"),
                          (ARDUINO, "STAGE,IDLE"), (ARDUINO, "STATE,300,0,0,IDLE,0,0")]
    assert g.stage == IDLE and g.strikes == 0 and g.result is None
    assert g.tick(2.1) == []                                    # 剛送過，200 ms 內不重複
    assert lines(g.tick(2.2), PC) == ["STATE,300,0,0,IDLE,0,0"]  # 之後照常廣播
    g.tick(50.0)
    assert g.remaining_sec == 300                               # 倒數停了


def test_reset_in_idle_only_acks():
    g = connected()
    assert lines(g.handle(PC, msg("RESET,7"), 0.0)) == [(PC, "ACK,7")]


def test_reset_from_over_then_start_again():
    g = started()
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON" if i == 1 else f"FAIL,{i},MORSE"), 1.0)
    assert g.stage == OVER
    assert lines(g.handle(PC, msg("RESET,1001"), 2.0), PC)[:2] == ["ACK,1001", "STAGE,IDLE"]
    out = g.handle(PC, msg("START,1002"), 3.0)
    assert lines(out, PC) == ["ACK,1002", *setup(g), "GAME_START,300"]
    assert g.strikes == 0 and g.start_seq == 1002


def test_start_directly_from_over():
    g = started()
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON" if i == 1 else f"FAIL,{i},MORSE"), 1.0)
    out = g.handle(PC, msg("START,1005"), 2.0)  # OVER 也接受 START
    assert "GAME_START,300" in lines(out, PC)
    assert g.stage == EXPLORE and g.strikes == 0


@pytest.mark.parametrize("bad", ["START", "START,abc", "START,1,2", "START,-5", "RESET",
                                 "RESET,1_0", "START,+3"])
def test_bad_start_reset_is_protocol_error(bad):
    g = connected()
    with pytest.raises(ProtocolError):
        g.handle(PC, msg(bad), 0.0)
    assert g.stage == IDLE


# --- 除錯指令 DEBUG,START／DEBUG,RESET（只在 --debug，不在協定裡）------------------------


def test_debug_start_needs_debug_flag():
    g = connected(GameConfig(debug=False))
    assert g.handle(PC, msg("DEBUG,START"), 0.0) == []
    assert g.stage == IDLE


def test_debug_start_sends_modules_and_game_start_without_touching_start_seq():
    g = connected()
    out = g.handle(PC, msg("DEBUG,START"), 1.0)
    assert lines(out, PC) == [*setup(g), "GAME_START,300"]
    assert lines(out, ARDUINO) == [*setup(g), "GAME_START,300"]
    assert g.stage == EXPLORE and g.start_seq is None


def test_modules_without_morse_is_13():
    g = connected(GameConfig(debug=True, morse=False))
    out = g.handle(ARDUINO, msg("DEBUG,START"), 0.0)  # 任何一端送都可以
    assert "MODULES,13" in lines(out, ARDUINO)


def test_debug_start_ignored_while_playing_and_debug_reset_goes_idle():
    g = started()
    assert g.handle(PC, msg("DEBUG,START"), 1.0) == []
    out = g.handle(ARDUINO, msg("DEBUG,RESET"), 2.0)  # 任何一端送都可以；跟 RESET 一樣送 STAGE,IDLE
    assert lines(out, PC) == ["STAGE,IDLE", "STATE,300,0,0,IDLE,0,0"]
    assert g.stage == IDLE and g.start_seq == START_SEQ


def test_bad_debug_action_is_protocol_error():
    g = connected()
    with pytest.raises(ProtocolError):
        g.handle(PC, msg("DEBUG,FOO"), 0.0)


# --- 倒數 ---------------------------------------------------------------------


def test_countdown_and_time_out():
    g = started(GameConfig(debug=True, time_limit_sec=3))
    t = 0.0
    seen = []
    over = []
    while t < 4.0:
        t += 0.02
        out = g.tick(t)
        seen += [line for line in lines(out, PC) if line.startswith("STATE")]
        over += [o for o in lines(out) if o[1].startswith("GAME_OVER")]
    secs = [int(s.split(",")[1]) for s in seen]
    assert secs[0] == 3 and 2 in secs and 1 in secs and secs[-1] == 0
    assert secs == sorted(secs, reverse=True)  # 只會往下數
    # PROTOCOL 4.3：GAME_OVER 對 PC 連送 3 次、Arduino 1 次
    assert over == [(PC, "GAME_OVER,LOSE,TIME")] * 3 + [(ARDUINO, "GAME_OVER,LOSE,TIME")]
    assert g.stage == OVER
    # OVER 時 STATE 照常廣播，秒數停住
    assert lines(g.tick(10.0), PC) == [f"STATE,0,0,0,OVER,{xy(g)}"]


def test_remaining_seconds_round_up():
    g = started(GameConfig(debug=True, time_limit_sec=300))
    g.tick(0.5)
    assert g.remaining_sec == 300  # 299.5 秒 → 顯示 300
    g.tick(1.0)
    assert g.remaining_sec == 299


def test_clock_does_not_run_in_idle():
    g = connected()
    g.tick(100.0)
    assert g.remaining_sec == 300


# --- SOLVED／FAIL、失誤、seq -------------------------------------------------------


def test_fail_gives_ack_and_strike():
    g = started()
    out = g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    assert lines(out) == [(ARDUINO, "ACK,1"), (ARDUINO, "STRIKE,1")]
    assert g.strikes == 1
    assert lines(g.tick(1.0), PC) == [f"STATE,299,1,0,EXPLORE,{xy(g)}"]


def test_duplicate_seq_only_acks():
    g = started()
    g.handle(ARDUINO, msg("FAIL,7,BUTTON"), 1.0)
    out = g.handle(ARDUINO, msg("FAIL,7,BUTTON"), 1.1)  # 同一個 seq 又來一次
    assert lines(out) == [(ARDUINO, "ACK,7")]
    assert g.strikes == 1


def test_three_strikes_lose():
    g = started()
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    g.handle(ARDUINO, msg("FAIL,2,MORSE"), 2.0)
    out = g.handle(ARDUINO, msg("FAIL,3,MORSE"), 3.0)
    assert (ARDUINO, "STRIKE,3") in lines(out)
    assert lines(out, PC) == ["GAME_OVER,LOSE,STRIKES"] * 3
    assert g.stage == OVER
    g.tick(10.0)
    assert g.remaining_sec == 297  # 結束後倒數停在結束時的值


def test_seq_is_per_source_and_only_arduino_hello_clears():
    g = started(GameConfig(max_strikes=9))
    g.handle(ARDUINO, msg("FAIL,1001,BUTTON"), 1.0)
    out = g.handle(PC, msg("FAIL,1001,TRAP"), 1.0)  # PC 的 1001 是另一個來源的，要算
    assert lines(out) == [(PC, "ACK,1001"), (ARDUINO, "STRIKE,2")]
    g.handle(ARDUINO, msg("HELLO"), 4.0)              # Arduino 重開機：清 Arduino 的紀錄
    g.handle(ARDUINO, msg("FAIL,1001,BUTTON"), 4.0)   # seq 從頭算 → 要算
    assert g.strikes == 3
    g.handle(PC, msg("HELLO"), 5.0)                   # v0.4：PC 的 HELLO 不清 PC 的紀錄
    assert lines(g.handle(PC, msg("FAIL,1001,TRAP"), 8.0)) == [(PC, "ACK,1001")]
    assert g.strikes == 3
    assert g.start_seq == START_SEQ                   # 也不清這局 START 的 seq


def test_new_game_keeps_seq_records_but_resets_round():
    g = started()
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    g.handle(PC, msg("RESET,1001"), 2.0)
    g.handle(PC, msg("START,1002"), 3.0)
    assert g.strikes == 0
    # v0.4：開新局不清 seq 紀錄。Arduino 沒重開時 seq 一直往上加，不會撞號；
    # 撞到就是重送，只回 ACK
    assert lines(g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 4.0)) == [(ARDUINO, "ACK,1")]
    assert g.strikes == 0
    g.handle(ARDUINO, msg("FAIL,2,BUTTON"), 4.0)
    assert g.strikes == 1


# --- 上一局晚到的事件（PROTOCOL 4.4、4.8 RESET 第 5 點）------------------------------------


def test_pc_events_older_than_this_start_are_ignored():
    g = started(start_seq=2000)
    assert lines(g.handle(PC, msg("FAIL,1999,TRAP"), 1.0)) == [(PC, "ACK,1999")]
    assert g.strikes == 0
    assert lines(g.handle(PC, msg("RESET,1999"), 1.0)) == [(PC, "ACK,1999")]  # 重送的舊 RESET
    assert g.stage == EXPLORE
    g.handle(PC, msg("FAIL,2001,TRAP"), 1.0)  # 這局的事件照常算
    assert g.strikes == 1


def test_late_event_from_previous_round_does_not_count_in_new_round():
    g = started(start_seq=1000)
    g.handle(PC, msg("RESET,1003"), 1.0)
    g.handle(PC, msg("START,1004"), 2.0)
    # 上一局送的 FAIL,1002,TRAP 卡在路上，新的一局開始後才到
    assert lines(g.handle(PC, msg("FAIL,1002,TRAP"), 3.0)) == [(PC, "ACK,1002")]
    assert g.strikes == 0


def test_old_start_never_opens_a_round():
    g = started(start_seq=1000)
    g.handle(PC, msg("RESET,1001"), 1.0)
    # 很久以前卡住的 START（比這局 START 舊）在 IDLE 時才到：只回 ACK、不開局
    assert lines(g.handle(PC, msg("START,999"), 2.0)) == [(PC, "ACK,999")]
    assert g.stage == IDLE
    # 這局 START 的重送也不會再開一局（就算它已經被擠出 seq 紀錄）
    for i in range(70):
        g.handle(PC, msg(f"FAIL,{1100 + i},TRAP"), 3.0)  # IDLE 時只回 ACK，但會擠掉舊紀錄
    assert lines(g.handle(PC, msg("START,1000"), 4.0)) == [(PC, "ACK,1000")]
    assert g.stage == IDLE


def test_duplicate_start_in_over_does_not_reopen():
    g = started()
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON" if i == 1 else f"FAIL,{i},MORSE"), 1.0)
    assert lines(g.handle(PC, msg(f"START,{START_SEQ}"), 2.0)) == [(PC, f"ACK,{START_SEQ}")]
    assert g.stage == OVER


def test_arduino_seq_is_not_compared_with_start_seq():
    g = started(start_seq=1795680000123)
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)  # Arduino 的 seq 從 1 開始，跟 START 無關
    assert g.strikes == 1


# --- 尖刺球（PROTOCOL 4.5）-----------------------------------------------------------


def test_trap_strikes_in_explore_with_cooldown():
    g = started(GameConfig(max_strikes=9))
    out = g.handle(PC, msg("FAIL,1001,TRAP"), 1.0)
    assert lines(out) == [(PC, "ACK,1001"), (ARDUINO, "STRIKE,1")]  # 平台不退回、不送 POS
    assert lines(g.handle(PC, msg("FAIL,1002,TRAP"), 2.9)) == [(PC, "ACK,1002")]  # 冷卻中
    assert g.strikes == 1
    g.handle(PC, msg("FAIL,1003,TRAP"), 3.0)  # 距離上一次算失誤的剛好 2 秒 → 算
    assert g.strikes == 2
    g.handle(PC, msg("FAIL,1004,TRAP"), 4.0)  # 冷卻從上一次「算失誤」的時間起算
    assert g.strikes == 2


def test_trap_cooldown_from_config():
    g = started(GameConfig.from_config({"trap": {"cooldown_ms": 500}}))
    g.handle(PC, msg("FAIL,1001,TRAP"), 1.0)
    g.handle(PC, msg("FAIL,1002,TRAP"), 1.5)
    assert g.strikes == 2


def test_trap_three_strikes_lose():
    g = started()
    for i, t in ((1001, 1.0), (1002, 4.0), (1003, 7.0)):
        out = g.handle(PC, msg(f"FAIL,{i},TRAP"), t)
    assert lines(out, PC) == ["ACK,1003"] + ["GAME_OVER,LOSE,STRIKES"] * 3
    assert g.stage == OVER


def test_trap_outside_explore_and_wrong_combos_only_ack():
    g = connected()
    assert lines(g.handle(PC, msg("FAIL,1,TRAP"), 0.0)) == [(PC, "ACK,1")]  # IDLE
    g = started()
    assert lines(g.handle(ARDUINO, msg("FAIL,1,TRAP"), 1.0)) == [(ARDUINO, "ACK,1")]  # 不對的那一端
    assert lines(g.handle(PC, msg("SOLVED,1001,TRAP"), 1.0)) == [(PC, "ACK,1001")]   # 表裡沒有
    assert lines(g.handle(PC, msg("FAIL,1002,UNLOCK"), 1.0)) == [(PC, "ACK,1002")]
    assert lines(g.handle(PC, msg("SOLVED,1003,SYNC"), 1.0)) == [(PC, "ACK,1003")]
    assert g.strikes == 0


def test_trap_cooldown_resets_on_new_round_and_reset():
    g = started(GameConfig(max_strikes=9))
    g.handle(PC, msg("FAIL,1001,TRAP"), 1.0)
    g.handle(PC, msg("RESET,1002"), 1.2)
    g.handle(PC, msg("START,1003"), 1.4)
    g.handle(PC, msg("FAIL,1004,TRAP"), 1.6)  # 新的一局冷卻歸零，0.6 秒後也算
    assert g.strikes == 1


# --- LEVER／POT 快取（PROTOCOL 4.6；轉送在 ④ 才做）-------------------------------------------


def _dirty(g):
    g.last_lever_sent, g.latest_pot = 30, 64


def test_sync_cache_cleared_on_arduino_hello_start_reset_and_reconnect():
    g = started()
    _dirty(g)
    g.handle(PC, msg("HELLO"), 1.0)  # PC 的 HELLO 不清
    assert (g.last_lever_sent, g.latest_pot) == (30, 64)
    g.handle(ARDUINO, msg("HELLO"), 1.0)
    assert (g.last_lever_sent, g.latest_pot) == (None, None)

    _dirty(g)
    g.handle(PC, msg("RESET,1001"), 2.0)
    assert (g.last_lever_sent, g.latest_pot) == (None, None)

    _dirty(g)
    g.handle(PC, msg("START,1002"), 3.0)
    assert (g.last_lever_sent, g.latest_pot) == (None, None)

    _dirty(g)
    g.on_link(ARDUINO, True, 4.0)  # 重新開埠＝Arduino 重開機
    assert (g.last_lever_sent, g.latest_pot) == (None, None)


def test_morse_defaults_off_when_config_omits_it():
    """12/8 砍摩斯碼：設定檔漏寫 features.morse 時也要當作關（A1）。開著的話會送 MODULES,15，
    永遠等不到 SOLVED,MORSE、進不了 SYNC。"""
    assert GameConfig().morse is False
    g = Game(GameConfig.from_config({"game": {}}))          # 設定檔完全沒有 features
    g.handle(PC, msg("HELLO"), 0.0)
    g.on_link(ARDUINO, True, 0.0)
    out = g.handle(PC, msg("START,1000"), 0.0)
    assert lines(out, ARDUINO)[0] == "MODULES,13"
    assert not any(line.startswith("CFG,MORSE") for line in lines(out, ARDUINO))
    assert sorted(g.gmap.clues) == [1]                       # 地圖只有按鈕的線索
    # 只解按鈕、走到出口就進 SYNC
    g.pos = g.gmap.exit
    out = g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)
    assert ("arduino", "STAGE,SYNC") in lines(out) and g.stage == SYNC


# --- 設定檔 -----------------------------------------------------------------------


def test_config_defaults_and_new_keys():
    c = GameConfig.from_config({})
    assert (c.morse, c.finale, c.trap_cooldown_ms, c.enabled_mask) == (False, False, 2000, 13)
    c = GameConfig.from_config({"features": {"morse": False, "finale": True},
                                "trap": {"cooldown_ms": 1500}})
    assert (c.morse, c.finale, c.trap_cooldown_ms, c.enabled_mask) == (False, True, 1500, 13)


def test_fail_outside_explore_is_ignored_but_acked():
    g = connected()  # IDLE
    assert lines(g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 0.0)) == [(ARDUINO, "ACK,1")]
    assert g.strikes == 0


def test_event_from_wrong_side_is_ignored():
    g = started()
    assert lines(g.handle(PC, msg("FAIL,1001,BUTTON"), 1.0)) == [(PC, "ACK,1001")]
    assert g.strikes == 0


def test_solved_sets_mask_and_locks_module():
    g = started()
    assert lines(g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)) == [(ARDUINO, "ACK,1")]
    assert g.solved_mask == 1
    g.handle(ARDUINO, msg("FAIL,2,BUTTON"), 2.0)  # 已解除的模組不再算失誤
    assert g.strikes == 0


def test_disabled_morse_is_ignored():
    g = started(GameConfig(debug=True, morse=False))
    g.handle(ARDUINO, msg("FAIL,1,MORSE"), 1.0)
    g.handle(ARDUINO, msg("SOLVED,2,MORSE"), 1.0)
    assert g.strikes == 0 and g.solved_mask == 0


@pytest.mark.parametrize("bad", ["FAIL,1", "FAIL,x,BUTTON", "FAIL,-1,BUTTON",
                                 "SOLVED,1,KEYPAD", "FAIL,1,BUTTON,2", "FAIL,1_0,BUTTON"])
def test_bad_event_is_protocol_error(bad):
    g = started()
    with pytest.raises(ProtocolError):
        g.handle(ARDUINO, msg(bad), 1.0)
    assert g.strikes == 0


# --- 遊戲中／結束後收到 HELLO：補送整局（PROTOCOL 4.1）--------------------------------


def test_hello_in_game_resends_setup_stage_state():
    g = started()
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    out = g.handle(PC, msg("HELLO"), 2.0)
    assert lines(out, PC) == ["ACK,HELLO", *setup(g), "STAGE,EXPLORE",
                              f"STATE,298,1,0,EXPLORE,{xy(g)}"]


def test_hello_in_over_ends_with_game_over():
    g = started()
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON" if i == 1 else f"FAIL,{i},MORSE"), 1.0)
    out = lines(g.handle(PC, msg("HELLO"), 5.0), PC)
    assert out[:len(setup(g)) + 2] == ["ACK,HELLO", *setup(g), "STAGE,OVER"]
    assert out[-3:] == ["GAME_OVER,LOSE,STRIKES"] * 3
    out = lines(g.handle(ARDUINO, msg("HELLO"), 5.0), ARDUINO)
    assert out[-1] == "GAME_OVER,LOSE,STRIKES" and out.count("GAME_OVER,LOSE,STRIKES") == 1


def test_arduino_reconnect_in_game_resends():
    g = started()
    g.on_link(ARDUINO, False, 1.0)
    out = lines(g.on_link(ARDUINO, True, 2.0), ARDUINO)
    assert out == [*setup(g), "STAGE,EXPLORE", f"STATE,298,0,0,EXPLORE,{xy(g)}"]


# --- SeqTracker ---------------------------------------------------------------------


def test_seq_tracker_forgets_old_entries():
    t = SeqTracker(keep=3)
    assert all(t.check_and_add("a", s) for s in (1, 2, 3, 4))
    assert t.check_and_add("a", 1)       # 1 已經被擠掉（Arduino seq 繞回時用得到）
    assert not t.check_and_add("a", 4)


# --- ③ 地圖與平台（PROTOCOL 4.2、4.5）--------------------------------------------------

from crossdefuse import mapgen  # noqa: E402

FIELD = (
    "...E...."
    "........"
    "........"
    "........"
    ".1......"
    "........"
    "...T...."
    "........"
)


def with_map(g, start=(3, 7)):
    """把這局的地圖換成上面這張固定的圖（平台移動的測試用）。"""
    g.gmap = mapgen.GameMap.from_field(8, 8, FIELD, start)
    g.pos = start
    g.setup_lines[-1] = g.gmap.to_map_line() + "\n"  # 補送時的 MAP 也換成這張
    return g


def test_start_generates_a_valid_map_and_sends_it():
    g = started()
    m = g.gmap
    assert mapgen.check(m) == []                     # 起點是空格、只有一個 E、有安全路線、要繞路
    assert g.pos == m.start and m.start[1] == 7 and m.exit[1] == 0
    assert sorted(m.clues) == [1, 2]
    assert len(m.to_map_line()) == 72


def test_morse_off_map_has_only_button_clue():
    g = started(GameConfig(morse=False))
    assert sorted(g.gmap.clues) == [1]
    assert "MODULES,13" in setup(g)


def test_seed_gives_same_maps_in_same_order():
    def maps(seed):
        g = started(GameConfig(seed=seed))
        first = g.gmap
        g.handle(PC, msg("RESET,1001"), 1.0)
        g.handle(PC, msg("START,1002"), 2.0)
        return first, g.gmap

    a1, a2 = maps(7)
    b1, b2 = maps(7)
    assert (a1, a2) == (b1, b2)   # 同一個種子：第 1 局、第 2 局的圖都一樣
    assert a1 != a2               # 同一次執行裡，每一局的圖不一樣
    assert maps(8)[0] != a1


def test_dir_moves_platform_and_sends_pos_to_both():
    g = with_map(started())
    out = g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    assert lines(out) == [(PC, "POS,3,6"), (ARDUINO, "POS,3,6")]  # (3,6) 是尖刺球：照常移動
    assert g.pos == (3, 6) and g.strikes == 0
    assert lines(g.tick(1.0), PC) == ["STATE,299,0,0,EXPLORE,3,6"]


def test_dir_ignored_while_platform_is_moving():
    g = with_map(started(GameConfig(move_time_ms=1000)))
    g.handle(ARDUINO, msg("DIR,LEFT"), 1.0)
    assert g.handle(ARDUINO, msg("DIR,LEFT"), 1.5) == []        # 還在移動
    g.tick(1.5)
    assert g.platform_moving
    g.tick(2.0)
    assert not g.platform_moving
    assert lines(g.handle(ARDUINO, msg("DIR,LEFT"), 2.0), PC) == ["POS,1,7"]


def test_wall_does_nothing_and_does_not_block_next_move():
    g = with_map(started())
    assert g.handle(ARDUINO, msg("DIR,DOWN"), 1.0) == []        # 撞牆：不動、不送任何訊息
    assert g.pos == (3, 7) and g.strikes == 0
    assert lines(g.handle(ARDUINO, msg("DIR,RIGHT"), 1.0), PC) == ["POS,4,7"]  # 馬上可以再按


def test_dir_only_in_explore_only_from_arduino_only_with_buttons():
    g = connected()
    assert g.handle(ARDUINO, msg("DIR,UP"), 0.0) == []           # IDLE
    g = with_map(started())
    assert g.handle(PC, msg("DIR,UP"), 1.0) == []                # PC 送的不算
    g = with_map(started(GameConfig(platform_input="voice")))
    assert g.handle(ARDUINO, msg("DIR,UP"), 1.0) == []           # 改用語音時忽略方向鈕
    g = with_map(started())
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON"), 1.0)
    assert g.stage == OVER and g.handle(ARDUINO, msg("DIR,UP"), 5.0) == []


@pytest.mark.parametrize("bad", ["DIR", "DIR,U", "DIR,up", "DIR,UP,1", "DIR,NORTH"])
def test_bad_dir_is_protocol_error(bad):
    g = with_map(started())
    with pytest.raises(ProtocolError):
        g.handle(ARDUINO, msg(bad), 1.0)
    assert g.pos == (3, 7)


def test_hello_resends_current_pos_not_start():
    g = with_map(started())
    g.handle(ARDUINO, msg("DIR,LEFT"), 1.0)
    out = lines(g.handle(PC, msg("HELLO"), 3.0), PC)
    n = len(g.setup_lines)
    assert out[0] == "ACK,HELLO" and out[1] == "MODULES,15" and out[2].startswith("CFG,SERIAL,")
    assert out[n:n + 2] == ["MAP,8,8," + FIELD, "POS,2,7"]   # out[0] 是 ACK,HELLO
    assert out[-1] == "STATE,297,0,0,EXPLORE,2,7"


def test_reset_clears_map_and_pos():
    g = with_map(started())
    g.handle(ARDUINO, msg("DIR,LEFT"), 1.0)
    out = g.handle(PC, msg("RESET,1001"), 2.0)
    assert (PC, "STATE,300,0,0,IDLE,0,0") in lines(out)          # IDLE 座標固定 0,0
    assert g.gmap is None and g.pos == (0, 0)
    assert g.handle(ARDUINO, msg("DIR,UP"), 3.0) == []


def test_config_platform_input_and_move_time():
    c = GameConfig.from_config({"game": {"move_time_ms": 600},
                                "features": {"platform_input": "voice"}})
    assert (c.move_time_ms, c.platform_input) == (600, "voice")
    assert GameConfig.from_config({}).platform_input == "buttons"
    with pytest.raises(ValueError):
        GameConfig.from_config({"features": {"platform_input": "keyboard"}})


# --- ⑤a 出題與進 SYNC（PROTOCOL 3.1、4.2）----------------------------------------------


def test_start_sends_cfg_for_enabled_modules_in_order():
    g = started()  # 測試的完整版：摩斯碼開
    names = [line.split(",")[1] for line in setup(g) if line.startswith("CFG,")]
    assert names == ["SERIAL", "BUTTON", "MORSE", "SYNC", "WIRES"]
    g = started(GameConfig(morse=False))
    names = [line.split(",")[1] for line in setup(g) if line.startswith("CFG,")]
    assert names == ["SERIAL", "BUTTON", "SYNC", "WIRES"]   # 沒啟用摩斯碼就不送 CFG,MORSE


def test_seed_gives_same_puzzle():
    a, b = started(GameConfig(seed=11)), started(GameConfig(seed=11))
    assert a.puzzle == b.puzzle and a.gmap == b.gmap


def near_exit(cfg=None):
    """平台在出口 E（3,0）正下方的一局：DIR,UP 一步就到 E。"""
    return with_map(started(cfg or GameConfig(morse=False)), start=(3, 1))


def test_sync_waits_until_platform_stops_on_exit():
    g = near_exit()
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)     # 模組解完，但平台還沒到 E
    assert g.stage == EXPLORE
    g.handle(ARDUINO, msg("DIR,UP"), 2.0)              # 移進 E
    assert not any(line.startswith("STAGE") for line in lines(g.tick(2.5), PC))  # 還在移動
    assert g.stage == EXPLORE
    out = g.tick(3.0)                                  # 移動結束
    assert (PC, "STAGE,SYNC") in lines(out) and (ARDUINO, "STAGE,SYNC") in lines(out)
    assert g.stage == SYNC
    assert lines(g.tick(3.2), PC) == ["STATE,297,0,1,SYNC,3,0"]   # 開局後 3.2 秒


def test_sync_immediately_when_last_module_solved_on_exit():
    g = near_exit()
    g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    g.tick(2.0)                                        # 停在 E，但按鈕還沒解
    assert g.stage == EXPLORE
    out = g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 5.0)
    assert lines(out) == [(ARDUINO, "ACK,1"), (PC, "STAGE,SYNC"), (ARDUINO, "STAGE,SYNC")]


def test_sync_needs_morse_too_when_enabled():
    g = near_exit(GameConfig(morse=True))
    g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    g.tick(2.0)
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 3.0)
    assert g.stage == EXPLORE                          # 摩斯碼還沒解
    out = g.handle(ARDUINO, msg("SOLVED,2,MORSE"), 4.0)
    assert (PC, "STAGE,SYNC") in lines(out) and g.solved_mask == 3


def test_no_sync_when_platform_leaves_exit_or_not_there():
    g = with_map(started(GameConfig(morse=False)))     # 起點 (3,7)，離 E 很遠
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)
    for t in (1.0, 5.0, 9.0):
        assert not any(line.startswith("STAGE") for line in lines(g.tick(t), PC))
    assert g.stage == EXPLORE
    g.handle(ARDUINO, msg("DIR,UP"), 10.0)             # 往上一格，還不是 E
    g.tick(12.0)
    assert g.stage == EXPLORE


def test_in_sync_dir_button_and_trap_do_nothing_but_clock_runs():
    g = near_exit()
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)
    g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    g.tick(2.0)
    assert g.stage == SYNC
    assert g.handle(ARDUINO, msg("DIR,DOWN"), 3.0) == []          # 平台留在 E
    assert lines(g.handle(ARDUINO, msg("FAIL,2,BUTTON"), 3.0)) == [(ARDUINO, "ACK,2")]
    assert lines(g.handle(PC, msg("FAIL,1001,TRAP"), 3.0)) == [(PC, "ACK,1001")]
    assert g.strikes == 0 and g.pos == (3, 0)
    g.tick(10.0)
    assert g.remaining_sec == 290                                  # SYNC 時倒數照跑


def test_hello_in_sync_resends_stage_sync_and_reset_goes_idle():
    g = near_exit()
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)
    g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    g.tick(2.0)
    out = lines(g.handle(PC, msg("HELLO"), 3.0), PC)
    assert "STAGE,SYNC" in out and any(line.startswith("CFG,SYNC,") for line in out)
    g.handle(PC, msg("RESET,1001"), 4.0)
    assert g.stage == IDLE and g.puzzle is None


# --- ④ 同步鎖（PROTOCOL 4.6）---------------------------------------------------------

def in_sync(knob=3, lever=6, cfg=None):
    """已經進入 SYNC 的一局（t = 2.0），同步鎖目標換成旋鈕 knob、拉桿 lever。"""
    g = near_exit(cfg or GameConfig(morse=False))
    g.puzzle = dataclasses.replace(g.puzzle, sync_knob=knob, sync_lever=lever)
    g.handle(ARDUINO, msg("SOLVED,1,BUTTON"), 1.0)
    g.handle(ARDUINO, msg("DIR,UP"), 1.0)
    g.tick(2.0)
    assert g.stage == SYNC
    return g


# 目標刻度 → 0–100：3 → 33.3、6 → 66.7（PROTOCOL 4.6 的換算）
POT_ON, LEVER_ON = "POT,33", "LEVER,67"


def test_pot_is_forwarded_to_pc_right_away():
    g = in_sync()
    assert lines(g.handle(ARDUINO, msg("POT,40"), 3.0)) == [(PC, "POT,40")]
    assert g.latest_pot == 40


def ticks(g, start, end, step=0.02):
    """每 20 ms tick 一次（跟主迴圈一樣），回傳全部輸出。"""
    out, t = [], start
    while t < end - 1e-9:
        out += g.tick(t)
        t += step
    return out


def test_latest_pot_is_resent_after_every_state_to_pc():
    g = in_sync()
    assert not any(o.line.startswith("POT") for o in ticks(g, 2.0, 2.5))  # 還沒收過 POT：不送
    g.handle(ARDUINO, msg("POT,40"), 2.5)
    out = ticks(g, 2.5, 3.5)
    pc = lines(out, PC)
    states = [i for i, line in enumerate(pc) if line.startswith("STATE")]
    assert len(states) == 5                                            # 1 秒 5 次（每 200 ms）
    assert all(pc[i + 1] == "POT,40" for i in states)                  # 每次 STATE 後面都接 POT
    assert pc.count("POT,40") == 5
    assert not any(line.startswith("POT") for line in lines(out, ARDUINO))  # 不重送給 Arduino


def test_lever_is_forwarded_to_arduino_only_when_it_changes():
    g = in_sync()
    assert lines(g.handle(PC, msg("LEVER,30"), 3.0)) == [(ARDUINO, "LEVER,30")]
    assert g.handle(PC, msg("LEVER,30"), 3.2) == []                    # Unity 每 200 ms 的重送
    assert lines(g.handle(PC, msg("LEVER,31"), 3.4)) == [(ARDUINO, "LEVER,31")]
    g.handle(ARDUINO, msg("HELLO"), 3.5)                               # Arduino 重開機
    assert lines(g.handle(PC, msg("LEVER,31"), 3.6)) == [(ARDUINO, "LEVER,31")]  # 一定再轉一次


def test_pot_lever_ignored_outside_sync_and_from_wrong_side():
    g = with_map(started())                                            # EXPLORE
    assert g.handle(ARDUINO, msg("POT,50"), 1.0) == []
    assert g.handle(PC, msg("LEVER,50"), 1.0) == []
    assert g.latest_pot is None and g.latest_lever is None
    g = in_sync()
    assert g.handle(PC, msg("POT,50"), 3.0) == []                      # POT 只收 Arduino
    assert g.handle(ARDUINO, msg("LEVER,50"), 3.0) == []               # LEVER 只收 PC
    assert g.latest_pot is None and g.latest_lever is None


@pytest.mark.parametrize("bad", ["POT", "POT,101", "POT,-1", "POT,5,6", "LEVER,abc", "LEVER,1_0",
                                 "LEVER,+5"])
def test_bad_pot_lever_is_protocol_error(bad):
    g = in_sync()
    with pytest.raises(ProtocolError):
        g.handle(ARDUINO if bad.startswith("POT") else PC, msg(bad), 3.0)


def test_both_on_target_for_1_5_seconds_opens_the_lock():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)                                   # 兩邊都對準：開始計時
    assert g.sync_hold_since == 3.0
    assert not any(o.line.startswith("STAGE") for o in g.tick(4.4))
    out = lines(g.tick(4.5))                                           # 維持滿 1.5 秒
    assert (PC, "STAGE,DEFUSE") in out and (ARDUINO, "STAGE,DEFUSE") in out
    assert g.stage == DEFUSE and g.solved_mask == 1 | 4                # BUTTON＋SYNC
    assert any(line.startswith("STATE,") and ",0,5,DEFUSE,3,0" in line
               for line in lines(ticks(g, 4.5, 5.0), PC))


def test_leaving_the_range_restarts_the_timer():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)
    g.handle(ARDUINO, msg("POT,50"), 4.0)                              # 旋鈕跑掉
    assert g.sync_hold_since is None
    g.handle(ARDUINO, msg(POT_ON), 4.2)                                # 再對回來：從 4.2 重算
    g.tick(5.6)
    assert g.stage == SYNC
    g.tick(5.7)
    assert g.stage == DEFUSE


def test_only_one_side_on_target_never_opens():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg("LEVER,20"), 3.0)
    g.tick(20.0)
    assert g.stage == SYNC and g.sync_hold_since is None


def test_tolerance_is_half_a_step_each_way():
    g = in_sync(knob=3, lever=6)
    # 刻度 6 的 ±0.5 格＝5.5–6.5 → 0–100 的 61.1–72.2
    assert [g._on_target(v, 6) for v in (61, 62, 72, 73)] == [False, True, True, False]
    assert [g._on_target(v, 3) for v in (27, 28, 38, 39)] == [False, True, True, False]
    assert g._on_target(None, 6) is False


def test_sync_settings_from_config():
    c = GameConfig.from_config({"sync": {"tolerance_steps": 1.0, "hold_ms": 500}})
    assert (c.sync_tolerance_steps, c.sync_hold_ms) == (1.0, 500)
    assert (GameConfig().sync_tolerance_steps, GameConfig().sync_hold_ms) == (0.5, 1500)
    g = in_sync(cfg=GameConfig(morse=False, sync_tolerance_steps=1.0, sync_hold_ms=500))
    g.handle(ARDUINO, msg("POT,23"), 3.0)                              # 2.07：目標 3 的 ±1 格內
    g.handle(PC, msg("LEVER,56"), 3.0)                                 # 5.04：目標 6 的 ±1 格內
    g.tick(3.5)
    assert g.stage == DEFUSE


def test_arduino_reboot_in_sync_clears_pot_and_restarts_timer():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)
    g.handle(ARDUINO, msg("HELLO"), 4.0)                               # 旋鈕的值不知道了
    assert g.latest_pot is None and g.sync_hold_since is None and g.latest_lever == 67
    assert not any(o.line.startswith("POT") for o in g.tick(4.2))      # 沒有 POT 可重送
    g.handle(ARDUINO, msg(POT_ON), 4.5)                                # Arduino 回到 SYNC 送目前值
    g.tick(6.0)
    assert g.stage == DEFUSE


def test_after_defuse_pot_lever_are_ignored_and_pot_not_resent():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)
    g.tick(4.5)
    assert g.stage == DEFUSE
    assert g.handle(ARDUINO, msg("POT,10"), 5.0) == [] and g.handle(PC, msg("LEVER,10"), 5.0) == []
    assert not any(o.line.startswith("POT") for o in g.tick(5.0) + g.tick(5.2))


def test_reset_in_sync_clears_lock_state():
    g = in_sync()
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)
    g.handle(PC, msg("RESET,1001"), 3.5)
    assert g.stage == IDLE and g.latest_pot is None and g.latest_lever is None
    assert g.sync_hold_since is None and g.last_lever_sent is None


# --- ⑤ 拔線、結尾、勝利（PROTOCOL 3.1、4.4）---------------------------------------------

FINALE = GameConfig(morse=False, finale=True)


def in_defuse(cfg=None):
    """同步鎖剛解開、進入 DEFUSE 的一局（t = 4.5，剩 296 秒）。Arduino 下一個 seq 用 2。"""
    g = in_sync(cfg=cfg)
    g.handle(ARDUINO, msg(POT_ON), 3.0)
    g.handle(PC, msg(LEVER_ON), 3.0)
    g.tick(4.5)
    assert g.stage == DEFUSE
    return g


def stage_lines(out):
    return [(o.dest, o.line.rstrip("\n")) for o in out if o.line.startswith(("STAGE", "GAME_OVER"))]


def test_right_wire_without_finale_wins_right_away():
    g = in_defuse()                                                    # features.finale 預設關
    out = g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.2)
    assert lines(out, ARDUINO)[0] == "ACK,2"
    assert lines(out, PC) == ["GAME_OVER,WIN,DEFUSED"] * 3              # PC 連送 3 次
    assert lines(out, ARDUINO)[1:] == ["GAME_OVER,WIN,DEFUSED"]
    assert g.stage == OVER and g.result == ("WIN", "DEFUSED")
    assert g.solved_mask == 1 | 4 | 8                                  # BUTTON＋SYNC＋WIRES
    # 倒數停在拔對線的那一刻（4.5 → 5.2：296 秒）
    assert g.remaining_sec == 295
    later = lines(g.tick(30.0), PC)
    assert later == ["STATE,295,0,13,OVER,3,0"]


def test_wrong_wire_explodes_and_is_not_a_strike():
    g = in_defuse()
    out = g.handle(ARDUINO, msg("FAIL,2,WIRES"), 5.0)
    assert lines(out, PC) == ["GAME_OVER,LOSE,WIRE"] * 3
    assert lines(out, ARDUINO) == ["ACK,2", "GAME_OVER,LOSE,WIRE"]
    assert g.strikes == 0 and not any(o.line.startswith("STRIKE") for o in out)
    assert g.solved_mask & 8 == 0


@pytest.mark.parametrize("line", ["SOLVED,2,WIRES", "FAIL,2,WIRES"])
def test_wires_before_defuse_are_ignored(line):
    g = near_exit()                                                    # EXPLORE
    assert g.handle(ARDUINO, msg(line), 1.0) == [Outbound(ARDUINO, "ACK,2\n")]
    assert g.stage == EXPLORE and g.strikes == 0 and g.solved_mask == 0
    g = in_sync()                                                      # SYNC
    assert lines(g.handle(ARDUINO, msg(line), 3.0)) == [(ARDUINO, "ACK,2")]
    assert g.stage == SYNC


def test_wires_from_pc_only_acks():
    g = in_defuse()
    assert lines(g.handle(PC, msg("SOLVED,1001,WIRES"), 5.0)) == [(PC, "ACK,1001")]
    assert g.stage == DEFUSE


def test_resent_wires_seq_only_acks():
    g = in_defuse(FINALE)
    g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.0)
    assert lines(g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.1)) == [(ARDUINO, "ACK,2")]
    assert g.stage == UNLOCK


def test_finale_on_goes_unlock_final_then_win():
    g = in_defuse(FINALE)
    out = g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.0)
    assert stage_lines(out) == [(PC, "STAGE,UNLOCK"), (ARDUINO, "STAGE,UNLOCK")]
    assert g.stage == UNLOCK and g.solved_mask == 13
    g.tick(10.0)
    assert g.remaining_sec == 290                                      # 倒數照跑
    out = g.handle(PC, msg("SOLVED,1001,UNLOCK"), 10.0)                 # VR 拉下拉桿
    assert lines(out, PC)[0] == "ACK,1001"
    assert stage_lines(out) == [(PC, "STAGE,FINAL"), (ARDUINO, "STAGE,FINAL")]
    assert g.stage == FINAL
    out = g.handle(ARDUINO, msg("SOLVED,3,FINAL"), 20.0)               # 鑰匙 OFF → ON
    assert lines(out, ARDUINO) == ["ACK,3", "GAME_OVER,WIN,DEFUSED"]
    assert lines(out, PC) == ["GAME_OVER,WIN,DEFUSED"] * 3
    assert g.stage == OVER and g.remaining_sec == 280                  # 鑰匙轉到 ON 才停
    assert lines(g.tick(40.0), PC) == ["STATE,280,0,13,OVER,3,0"]


def test_finale_steps_only_count_in_their_own_stage():
    g = in_defuse(FINALE)
    assert stage_lines(g.handle(ARDUINO, msg("SOLVED,2,FINAL"), 5.0)) == []   # DEFUSE 轉鑰匙
    assert stage_lines(g.handle(PC, msg("SOLVED,1001,UNLOCK"), 5.0)) == []    # DEFUSE 拉拉桿
    g.handle(ARDUINO, msg("SOLVED,3,WIRES"), 5.1)
    assert g.stage == UNLOCK
    assert stage_lines(g.handle(ARDUINO, msg("SOLVED,4,FINAL"), 5.2)) == []   # UNLOCK 轉鑰匙
    assert stage_lines(g.handle(ARDUINO, msg("FAIL,5,WIRES"), 5.3)) == []     # 再拔一條：忽略
    assert stage_lines(g.handle(ARDUINO, msg("SOLVED,6,UNLOCK"), 5.4)) == []  # 拉桿只收 PC
    assert g.stage == UNLOCK
    g.handle(PC, msg("SOLVED,1002,UNLOCK"), 5.5)
    assert g.stage == FINAL
    assert stage_lines(g.handle(PC, msg("SOLVED,1003,UNLOCK"), 5.6)) == []    # FINAL 再拉一次
    assert stage_lines(g.handle(PC, msg("SOLVED,1004,FINAL"), 5.7)) == []     # 鑰匙只收 Arduino
    assert g.stage == FINAL and g.strikes == 0


def test_without_finale_unlock_and_final_never_count():
    g = in_defuse()
    assert stage_lines(g.handle(PC, msg("SOLVED,1001,UNLOCK"), 5.0)) == []
    assert stage_lines(g.handle(ARDUINO, msg("SOLVED,2,FINAL"), 5.0)) == []
    assert g.stage == DEFUSE


def test_unlock_from_previous_round_only_acks():
    g = in_defuse(FINALE)
    g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.0)
    assert lines(g.handle(PC, msg(f"SOLVED,{START_SEQ - 1},UNLOCK"), 5.1)) == [
        (PC, f"ACK,{START_SEQ - 1}")]
    assert g.stage == UNLOCK


@pytest.mark.parametrize("steps", [["SOLVED,2,WIRES"], ["SOLVED,2,WIRES", "pc:SOLVED,1001,UNLOCK"]])
def test_time_out_in_unlock_or_final_loses(steps):
    g = in_defuse(FINALE)
    for step in steps:
        src, line = (PC, step[3:]) if step.startswith("pc:") else (ARDUINO, step)
        g.handle(src, msg(line), 5.0)
    assert g.stage in (UNLOCK, FINAL)
    out = g.tick(4.5 + 296)
    assert (PC, "GAME_OVER,LOSE,TIME") in stage_lines(out) and g.stage == OVER


def test_hello_in_final_and_after_win_resyncs():
    g = in_defuse(FINALE)
    g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.0)
    g.handle(PC, msg("SOLVED,1001,UNLOCK"), 5.0)
    out = lines(g.handle(PC, msg("HELLO"), 6.0), PC)
    assert "STAGE,FINAL" in out and out[-1].startswith("STATE,") and ",13,FINAL," in out[-1]
    g.handle(ARDUINO, msg("SOLVED,3,FINAL"), 7.0)
    out = lines(g.handle(ARDUINO, msg("HELLO"), 8.0), ARDUINO)          # Arduino 在 OVER 重開機
    assert out[-3:] == ["STAGE,OVER", out[-2], "GAME_OVER,WIN,DEFUSED"]
    assert out[-2].startswith("STATE,") and ",OVER," in out[-2]


@pytest.mark.parametrize("to", [UNLOCK, FINAL])
def test_reset_from_finale_stages_goes_idle(to):
    g = in_defuse(FINALE)
    g.handle(ARDUINO, msg("SOLVED,2,WIRES"), 5.0)
    if to == FINAL:
        g.handle(PC, msg("SOLVED,1001,UNLOCK"), 5.0)
    assert g.stage == to
    out = g.handle(PC, msg("RESET,1002"), 6.0)
    assert (PC, "STAGE,IDLE") in stage_lines(out) and g.stage == IDLE and g.solved_mask == 0


def test_finale_setting_from_config():
    assert GameConfig.from_config({"features": {"finale": True}}).finale is True
    assert GameConfig.from_config({}).finale is False
