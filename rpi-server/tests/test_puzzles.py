"""puzzles.py：每局出題（manuals/puzzle-rules.md、PROTOCOL 4.2）。"""

import random

from crossdefuse import puzzles
from crossdefuse.protocol import format_msg, parse_line
from crossdefuse.puzzles import Puzzle, button_mode, generate, wire_for

SEEDS = range(2000)


def test_button_mode_from_first_digit():
    # 規則表的兩個例子：4827 長按、7302 短按；0 算偶數
    assert button_mode("4827") == "HOLD"
    assert button_mode("7302") == "TAP"
    assert button_mode("0123") == "HOLD"
    assert [button_mode(f"{d}000") for d in range(10)] == ["HOLD", "TAP"] * 5


def test_wire_table_from_last_digit():
    assert wire_for("4827") == 2  # 規則表的例子：7 → 黃（2）
    expected = {"0": 4, "1": 4, "2": 1, "3": 1, "4": 5, "5": 5, "6": 2, "7": 2, "8": 3, "9": 3}
    assert {d: wire_for("000" + d) for d in "0123456789"} == expected


def test_button_colour_table():
    assert puzzles.BUTTON_DIGITS == {"R": 1, "B": 4, "Y": 5, "W": 3}


def test_morse_table_matches_frequency_list():
    assert puzzles.MORSE_SLOTS == {"BEAM": 0, "SLIP": 1, "TEAM": 2, "TRIP": 3,
                                   "SLOT": 4, "TRIM": 5, "SPIT": 6, "BEAT": 7}


def test_cfg_args_follow_protocol_examples_and_order():
    p = Puzzle("4827", "R", "SLOT", 3, 6)
    lines = [format_msg("CFG", *a).strip() for a in p.cfg_args()]
    assert lines == ["CFG,SERIAL,4827", "CFG,BUTTON,HOLD,R,1", "CFG,MORSE,SLOT,4",
                     "CFG,SYNC,3,6", "CFG,WIRES,2"]
    # 摩斯碼沒啟用時不送 CFG,MORSE
    assert [a[0] for a in p.cfg_args(morse=False)] == ["SERIAL", "BUTTON", "SYNC", "WIRES"]
    # 短按也照樣送顏色和數字
    assert Puzzle("7302", "B", "BEAM", 1, 2).cfg_args()[1] == ("BUTTON", "TAP", "B", 4)


def test_generated_puzzles_are_always_valid():
    seen = {"colour": set(), "word": set(), "first": set(), "last": set()}
    for s in SEEDS:
        p = generate(s)
        assert len(p.serial) == 4 and p.serial.isdigit()
        assert p.button_color in "RBYW" and p.button_digit == puzzles.BUTTON_DIGITS[p.button_color]
        assert p.morse_word in puzzles.MORSE_SLOTS
        assert 1 <= p.sync_knob <= 8 and 1 <= p.sync_lever <= 8 and p.sync_knob != p.sync_lever
        assert 1 <= p.wire <= 5
        for a in p.cfg_args():
            line = format_msg("CFG", *a)          # 格式合法、不超過 95 字元
            assert parse_line(line).args == tuple(str(x) for x in a)
        seen["colour"].add(p.button_color)
        seen["word"].add(p.morse_word)
        seen["first"].add(p.serial[0])
        seen["last"].add(p.serial[-1])
    # 每種顏色、單字、序號頭尾的數字都抽得到
    assert seen["colour"] == set("RBYW") and len(seen["word"]) == 8
    assert seen["first"] == seen["last"] == set("0123456789")


def test_serial_keeps_leading_zero():
    p = next(generate(s) for s in SEEDS if generate(s).serial.startswith("0"))
    assert p.cfg_args()[0] == ("SERIAL", p.serial) and len(p.serial) == 4


def test_same_seed_same_puzzle():
    assert generate(5) == generate(5)
    assert generate(random.Random(9)) == generate(random.Random(9))
    assert len({generate(s) for s in range(50)}) > 45
