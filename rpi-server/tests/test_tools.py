"""tools/keys.py：兩支假程式共用的快捷鍵。"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tools"))

from keys import Keys  # noqa: E402


def test_fake_unity_start_reset_use_seq_like_unity():
    k = Keys({"h": "HELLO"}, seq_start=1795680000123, unity_start=True)
    assert k.translate("start") == "START,1795680000123"
    assert k.translate("fail TRAP") == "FAIL,1795680000124,TRAP"   # 跟 SOLVED／FAIL 共用編號
    assert k.translate("RESET") == "RESET,1795680000125"
    assert k.translate("h") == "HELLO"


def test_fake_arduino_and_remote_send_debug_commands():
    k = Keys({"w": "DIR,UP"})
    assert k.translate("start") == "DEBUG,START"
    assert k.translate("reset") == "DEBUG,RESET"
    assert k.translate("fail BUTTON") == "FAIL,1,BUTTON"
    assert k.translate("w") == "DIR,UP"
    assert k.translate("POT,50") == "POT,50"


def test_map_view_draws_platform_on_pos():
    from keys import MapView
    v = MapView()
    assert v.feed("MAP,3,2,E.T1..") is None          # 先記住地圖，等 POS 再畫
    assert v.feed("POS,1,1") == "       E . T\n       1 @ ."
    assert v.feed("STATE,300,0,0,EXPLORE,1,1") is None
    v.feed("STAGE,IDLE")                              # 回到 IDLE 就清掉
    assert v.feed("POS,0,0") is None
    assert v.feed("MAP,3,2,bad") is None and v.feed("POS,x,1") is None


def test_pot_lever_shortcuts_and_aim():
    from keys import Keys, Answers
    t = Answers()
    k = Keys(dynamic={"aim": lambda: t.aim("POT")})
    assert k.translate("pot 33") == "POT,33" and k.translate("lever 67") == "LEVER,67"
    assert k.translate("aim") is None                 # 還沒收到 CFG,SYNC：不送
    t.feed("CFG,SYNC,3,6")
    assert k.translate("aim") == "POT,33"             # 3 × 100 / 9 = 33.3
    assert t.aim("LEVER") == "LEVER,67"               # 6 × 100 / 9 = 66.7
    assert [Answers.to_value(s) for s in range(1, 9)] == [11, 22, 33, 44, 56, 67, 78, 89]
    t.feed("STAGE,IDLE")
    assert t.knob is None and t.aim("LEVER") is None


def test_aim_values_are_always_on_target():
    """aim 送的值換回刻度，一定在目標的 ±0.5 格以內（伺服器才會判對準）。"""
    from keys import Answers
    for step in range(1, 9):
        v = Answers.to_value(step)
        assert abs(v * 9 - step * 100) <= 50


def test_state_filter_hides_repeated_state_and_pot():
    from keys import StateFilter
    f = StateFilter(show_all=False)
    assert [f.should_print(x) for x in ("POT,40", "POT,40", "POT,41", "STATE,1", "STATE,1", "ACK,1",
                                        "ACK,1")] == [True, False, True, True, False, True, True]
    assert StateFilter(show_all=True).should_print("POT,40")


def test_cut_judges_wire_like_the_arduino():
    from keys import Answers, Keys
    a = Answers()
    k = Keys(cut=a.cut)
    assert k.translate("cut 2") is None                # 還沒收到 CFG,WIRES：不送
    a.feed("CFG,WIRES,2")
    assert k.translate("cut 2") == "SOLVED,1,WIRES"
    assert k.translate("cut 4") == "FAIL,2,WIRES"
    assert k.translate("cut 6") is None and k.translate("cut x") is None
    assert "cut N" in k.help
    a.feed("STAGE,IDLE")
    assert a.wire is None
    assert Keys().translate("cut 2") == "cut 2"         # 假 Unity 沒有 cut：原封不動送出
    assert "cut N" not in Keys().help
