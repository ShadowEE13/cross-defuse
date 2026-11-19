from crossdefuse.game import ARDUINO, PC, Game, Outbound, Phase
from crossdefuse.protocol import parse_line


def test_pc_hello_gets_ack():
    g = Game()
    out = g.handle(PC, parse_line("HELLO"), now=0.0)
    assert out == [Outbound(PC, "ACK,HELLO\n")]
    assert g.pc_ready


def test_ready_only_when_both_connected():
    g = Game()
    g.handle(PC, parse_line("HELLO"), 0.0)
    assert g.phase is Phase.WAITING
    g.on_link(ARDUINO, True, 0.1)
    assert g.phase is Phase.READY


def test_arduino_disconnect_goes_back_to_waiting():
    g = Game()
    g.on_link(ARDUINO, True, 0.0)
    g.handle(PC, parse_line("HELLO"), 0.0)
    g.on_link(ARDUINO, False, 1.0)
    assert g.phase is Phase.WAITING


def test_pc_hello_again_is_ok():
    g = Game()
    g.handle(PC, parse_line("HELLO"), 0.0)
    out = g.handle(PC, parse_line("HELLO"), 5.0)  # Unity 重新啟動
    assert out == [Outbound(PC, "ACK,HELLO\n")]


def test_err_and_unknown_do_not_reply():
    g = Game()
    assert g.handle(ARDUINO, parse_line("ERR,STATE,1,2,3"), 0.0) == []
    assert g.handle(ARDUINO, parse_line("DIR,UP"), 0.0) == []


def test_arduino_boot_hello_gets_ack():
    # Arduino 開機時主動送 HELLO（PROTOCOL v0.3 4.1），樹莓派要回 ACK,HELLO
    g = Game()
    assert g.handle(ARDUINO, parse_line("HELLO"), 0.0) == [Outbound(ARDUINO, "ACK,HELLO\n")]
    # 握手狀態仍以序列埠那邊的 ACK,HELLO（LinkStatus）為準，這裡不改
    assert not g.arduino_ready
