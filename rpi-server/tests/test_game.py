"""game.py 的單元測試：只有邏輯，時間用假的，不需要網路或硬體。"""

import pytest

from crossdefuse.game import (ARDUINO, EXPLORE, IDLE, OVER, PC, Game, GameConfig, Outbound,
                              SeqTracker)
from crossdefuse.protocol import ProtocolError, parse_line


def msg(line):
    return parse_line(line)


def lines(out, dest=None):
    """把 Outbound 清單變成 [(目的地, 不含 \\n 的一行)]，或只取某個目的地的行。"""
    if dest is None:
        return [(o.dest, o.line.rstrip("\n")) for o in out]
    return [o.line.rstrip("\n") for o in out if o.dest == dest]


def connected(cfg=None, now=0.0):
    """PC 和 Arduino 都連上的 Game。"""
    g = Game(cfg or GameConfig(debug=True))
    g.handle(PC, msg("HELLO"), now)
    g.on_link(ARDUINO, True, now)
    g.tick(now)  # 把握手後第一次的 STATE 送掉
    return g


def started(cfg=None, now=0.0):
    g = connected(cfg, now)
    g.handle(PC, msg("DEBUG,START"), now)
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


# --- 開局（DEBUG,START）----------------------------------------------------------


def test_debug_start_needs_debug_flag():
    g = connected(GameConfig(debug=False))
    assert g.handle(PC, msg("DEBUG,START"), 0.0) == []
    assert g.stage == IDLE


def test_start_sends_modules_and_game_start_to_both():
    g = connected()
    out = g.handle(PC, msg("DEBUG,START"), 1.0)
    assert lines(out, PC) == ["MODULES,15", "GAME_START,300"]
    assert lines(out, ARDUINO) == ["MODULES,15", "GAME_START,300"]
    assert g.stage == EXPLORE
    # 開局後下一次 tick 立刻送 STATE
    assert lines(g.tick(1.0), PC) == ["STATE,300,0,0,EXPLORE,0,0"]


def test_modules_without_morse_is_13():
    g = connected(GameConfig(debug=True, morse=False))
    out = g.handle(ARDUINO, msg("DEBUG,START"), 0.0)  # 任何一端送都可以
    assert "MODULES,13" in lines(out, ARDUINO)


def test_start_ignored_while_playing_and_reset_goes_idle():
    g = started()
    assert g.handle(PC, msg("DEBUG,START"), 1.0) == []
    g.handle(PC, msg("DEBUG,RESET"), 2.0)
    assert g.stage == IDLE
    assert lines(g.tick(2.0), PC) == ["STATE,300,0,0,IDLE,0,0"]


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
    assert lines(g.tick(10.0), PC) == ["STATE,0,0,0,OVER,0,0"]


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
    assert lines(g.tick(1.0), PC) == ["STATE,299,1,0,EXPLORE,0,0"]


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


def test_seq_is_per_source_and_hello_clears_only_that_source():
    g = started()
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    assert lines(g.handle(PC, msg("FAIL,1,TRAP"), 1.0)) == [(PC, "ACK,1")]  # PC 的 1 是另一個
    g.handle(ARDUINO, msg("HELLO"), 2.0)            # Arduino 重開機
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 3.0)    # seq 從 1 重新算 → 要算
    assert g.strikes == 2
    out = g.handle(PC, msg("FAIL,1,TRAP"), 3.0)     # PC 的紀錄沒被清 → 只回 ACK
    assert lines(out) == [(PC, "ACK,1")]


def test_new_game_clears_seq_and_state():
    g = started()
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 1.0)
    g.handle(PC, msg("DEBUG,RESET"), 2.0)
    g.handle(PC, msg("DEBUG,START"), 3.0)
    assert g.strikes == 0
    g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 4.0)
    assert g.strikes == 1


def test_fail_outside_explore_is_ignored_but_acked():
    g = connected()  # IDLE
    assert lines(g.handle(ARDUINO, msg("FAIL,1,BUTTON"), 0.0)) == [(ARDUINO, "ACK,1")]
    assert g.strikes == 0


def test_event_from_wrong_side_is_ignored():
    g = started()
    assert lines(g.handle(PC, msg("FAIL,1,BUTTON"), 1.0)) == [(PC, "ACK,1")]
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
                                 "SOLVED,1,KEYPAD", "FAIL,1,BUTTON,2"])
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
    assert lines(out) == [(PC, "ACK,HELLO"), (PC, "MODULES,15"), (PC, "STAGE,EXPLORE"),
                          (PC, "STATE,298,1,0,EXPLORE,0,0")]


def test_hello_in_over_ends_with_game_over():
    g = started()
    for i in (1, 2, 3):
        g.handle(ARDUINO, msg(f"FAIL,{i},BUTTON" if i == 1 else f"FAIL,{i},MORSE"), 1.0)
    out = lines(g.handle(PC, msg("HELLO"), 5.0), PC)
    assert out[:3] == ["ACK,HELLO", "MODULES,15", "STAGE,OVER"]
    assert out[-3:] == ["GAME_OVER,LOSE,STRIKES"] * 3
    out = lines(g.handle(ARDUINO, msg("HELLO"), 5.0), ARDUINO)
    assert out[-1] == "GAME_OVER,LOSE,STRIKES" and out.count("GAME_OVER,LOSE,STRIKES") == 1


def test_arduino_reconnect_in_game_resends():
    g = started()
    g.on_link(ARDUINO, False, 1.0)
    out = lines(g.on_link(ARDUINO, True, 2.0), ARDUINO)
    assert out == ["MODULES,15", "STAGE,EXPLORE", "STATE,298,0,0,EXPLORE,0,0"]


# --- SeqTracker ---------------------------------------------------------------------


def test_seq_tracker_forgets_old_entries():
    t = SeqTracker(keep=3)
    assert all(t.check_and_add("a", s) for s in (1, 2, 3, 4))
    assert t.check_and_add("a", 1)       # 1 已經被擠掉（Arduino seq 繞回時用得到）
    assert not t.check_and_add("a", 4)
