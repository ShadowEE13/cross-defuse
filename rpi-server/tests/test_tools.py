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
