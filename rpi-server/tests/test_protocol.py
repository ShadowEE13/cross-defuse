import pytest

from crossdefuse.protocol import LineBuffer, Message, ProtocolError, format_msg, parse_line


def test_parse_basic():
    assert parse_line("STATE,287,1,9\n") == Message("STATE", ("287", "1", "9"))
    assert parse_line("HELLO") == Message("HELLO")


def test_parse_ignores_crlf_and_blank():
    assert parse_line("ACK,HELLO\r\n") == Message("ACK", ("HELLO",))
    assert parse_line("\r\n") is None
    assert parse_line("") is None


@pytest.mark.parametrize("bad", ["hello", "1ABC", "DIR, UP", "DIR,,UP", "DIR,", "A" * 300,
                                 "中文", "DIR,上", "POT,��", "DIR,U\x00P"])
def test_parse_rejects_bad_lines(bad):
    with pytest.raises(ProtocolError):
        parse_line(bad)


def test_arg_int():
    msg = parse_line("POT,64")
    assert msg.arg_int(0) == 64
    with pytest.raises(ProtocolError):
        msg.arg_int(1)
    with pytest.raises(ProtocolError):
        parse_line("POT,abc").arg_int(0)


def test_format_msg():
    assert format_msg("ACK", "HELLO") == "ACK,HELLO\n"
    assert format_msg("STATE", 287, 0, 9) == "STATE,287,0,9\n"
    assert format_msg("HELLO") == "HELLO\n"
    with pytest.raises(ValueError):
        format_msg("DIR", "UP,DOWN")
    with pytest.raises(ValueError):
        format_msg("bad")
    with pytest.raises(ValueError):
        format_msg("CFG", "中文")


def test_format_msg_fits_arduino_buffer():
    assert len(format_msg("MAP", 8, 8, "." * 64)) <= 96  # 8×8 地圖一行送得完
    with pytest.raises(ValueError):
        format_msg("MAP", "." * 100)


def test_line_buffer_joins_partial_reads():
    buf = LineBuffer()
    assert buf.feed(b"STA") == []
    assert buf.feed(b"TE,287\r\nDIR,U") == ["STATE,287"]
    assert buf.feed(b"P\n\n") == ["DIR,UP"]


def test_line_buffer_drops_too_long_line():
    buf = LineBuffer(max_len=8)
    assert buf.feed(b"0123456789ABC\nOK\n") == ["OK"]
