"""連線的整合測試：用本機 socket 假裝 Arduino 和 PC，不需要任何硬體。"""

import queue
import socket
import threading
import time

import pytest

pytest.importorskip("serial")

from crossdefuse.links import LinkStatus, Received, SerialLink, UdpLink  # noqa: E402


def wait_for(q: queue.Queue, cls, timeout: float = 3.0):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        try:
            ev = q.get(timeout=0.05)
        except queue.Empty:
            continue
        if isinstance(ev, cls):
            return ev
    raise AssertionError(f"{timeout} 秒內沒收到 {cls.__name__}")


def test_serial_handshake_receive_and_disconnect():
    srv = socket.socket()
    srv.bind(("127.0.0.1", 0))
    srv.listen(1)
    port = srv.getsockname()[1]
    got_hello = threading.Event()
    conn_box = {}

    def fake_arduino():
        conn, _ = srv.accept()
        conn_box["conn"] = conn
        buf = b""
        while b"HELLO\n" not in buf:
            buf += conn.recv(64)
        got_hello.set()
        conn.sendall(b"ACK,HELLO\r\nDIR,UP\r\n")

    threading.Thread(target=fake_arduino, daemon=True).start()
    q: queue.Queue = queue.Queue()
    link = SerialLink("arduino", f"socket://127.0.0.1:{port}", 115200, q,
                      boot_wait=0.1, hello_interval=0.2, reconnect_interval=0.2)
    link.start()
    try:
        status = wait_for(q, LinkStatus)
        assert status == LinkStatus("arduino", True)
        assert got_hello.is_set()
        rx = wait_for(q, Received)
        assert rx == Received("arduino", "DIR,UP")

        conn_box["conn"].close()  # 模擬拔掉 USB
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", False)
    finally:
        link.close()
        srv.close()


def test_udp_receive_and_reply():
    q: queue.Queue = queue.Queue()
    pc = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    pc.bind(("127.0.0.1", 0))
    pc.settimeout(2.0)
    pc_port = pc.getsockname()[1]

    link = UdpLink("pc", 0, pc_port, q, bind_host="127.0.0.1")
    link.start()
    try:
        pc.sendto(b"HELLO\n", ("127.0.0.1", link.port))
        rx = wait_for(q, Received)
        assert rx.line == "HELLO" and rx.addr[0] == "127.0.0.1"

        assert link.send("ACK,HELLO\n") is False  # 還不知道 PC 位址
        link.set_peer(rx.addr[0])
        assert link.send("ACK,HELLO\n") is True
        data, _ = pc.recvfrom(64)
        assert data == b"ACK,HELLO\n"
    finally:
        link.close()
        pc.close()


def test_serial_lines_are_spaced():
    """一次送很多行給 Arduino 時，每行之間至少隔 line_gap（repo 審查 #2）。"""
    link = SerialLink("arduino", "socket://127.0.0.1:1", 115200, queue.Queue(), line_gap=0.005)

    class FakeSer:
        def __init__(self):
            self.times = []
            self.data = b""

        def write(self, b):
            self.times.append(time.monotonic())
            self.data += b

    fake = FakeSer()
    link._ser = fake          # 不開真的序列埠，只測送出執行緒
    link._writer.start()
    try:
        for i in range(10):
            assert link.send(f"L{i}\n")
        end = time.monotonic() + 3.0
        while len(fake.times) < 10 and time.monotonic() < end:
            time.sleep(0.01)
        assert fake.data == b"".join(f"L{i}\n".encode() for i in range(10))  # 順序不變
        gaps = [b - a for a, b in zip(fake.times, fake.times[1:])]
        assert min(gaps) >= 0.004
    finally:
        link._stop.set()
        link._writer.join(timeout=1.0)


def test_serial_send_when_closed_returns_false():
    link = SerialLink("arduino", "socket://127.0.0.1:1", 115200, queue.Queue())
    assert link.send("HELLO\n") is False


# --- v0.5 探測 Arduino 卡在開機程式（PROTOCOL 4.1）---------------------------------------


class ProbeDevice:
    """假 Mega：可以重複被連（每次開埠＝Mega 重開）。mode：
    - "ok"：每個 HELLO 都回 ACK,HELLO
    - "stuck"：每次連線只回第一個 HELLO（握手），之後卡住：只吐不成行的位元組，不回 ACK
    - "noise"：握手後對 HELLO 回一整行 BOOT（不是 ACK,HELLO）
    - "silent"：什麼都不回（開埠時又重開、卡在開機程式，連握手都沒回）
    """

    def __init__(self, mode: str) -> None:
        self.mode = mode
        self.srv = socket.socket()
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(4)
        self.port = self.srv.getsockname()[1]
        self.connections = 0
        self.hellos: list[float] = []   # 收到 HELLO 的時間
        self.other: list[bytes] = []    # 收到的其他行
        threading.Thread(target=self._accept, daemon=True).start()

    def _accept(self) -> None:
        while True:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                return
            self.connections += 1
            threading.Thread(target=self._serve, args=(conn,), daemon=True).start()

    def _serve(self, conn: socket.socket) -> None:
        buf, acked = b"", 0
        while True:
            try:
                data = conn.recv(256)
            except OSError:
                return
            if not data:
                return
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                if line != b"HELLO":
                    self.other.append(line)
                    continue
                self.hellos.append(time.monotonic())
                if self.mode == "silent":
                    continue
                if self.mode == "ok" or acked == 0:
                    conn.sendall(b"ACK,HELLO\r\n")
                    acked += 1
                elif self.mode == "noise":
                    conn.sendall(b"BOOT\r\n")    # 整行，但不是 ACK,HELLO
                else:
                    conn.sendall(b"\x14\x10")  # 開機程式可能吐的位元組：不成行，不算活著

    def close(self) -> None:
        self.srv.close()


def probe_link(dev: ProbeDevice, q: queue.Queue, interval=0.2, timeout=0.6,
               boot_wait=0.1) -> SerialLink:
    link = SerialLink("arduino", f"socket://127.0.0.1:{dev.port}", 115200, q,
                      boot_wait=boot_wait, hello_interval=0.2, reconnect_interval=0.2,
                      probe_interval=interval, probe_timeout=timeout)
    link.start()
    return link


def events(q: queue.Queue) -> list:
    out = []
    while True:
        try:
            out.append(q.get_nowait())
        except queue.Empty:
            return out


def test_probe_hello_every_interval_and_link_stays_when_acked():
    dev, q = ProbeDevice("ok"), queue.Queue()
    link = probe_link(dev, q)
    try:
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", True)
        t0 = time.monotonic()
        time.sleep(1.5)
        evs = events(q)
        assert not any(isinstance(e, LinkStatus) for e in evs)      # 沒有斷線、沒有重開
        assert not any(isinstance(e, Received) for e in evs)        # ACK,HELLO 不交給 game.py
        assert dev.connections == 1 and link.reopens == 0
        probes = [t for t in dev.hellos if t > t0 - 0.05]
        assert 6 <= len(probes) <= 9                                  # 1.5 秒、每 0.2 秒一次
        gaps = [b - a for a, b in zip(probes, probes[1:])]
        assert min(gaps) >= 0.15
    finally:
        link.close()
        dev.close()


def test_probe_timeout_reopens_port_and_handshakes_again():
    dev, q = ProbeDevice("stuck"), queue.Queue()
    link = probe_link(dev, q)
    try:
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", True)
        t_ready = time.monotonic()
        link.send("STATE,300,0,0,IDLE,0,0\n")
        assert wait_for(q, LinkStatus, timeout=2.0) == LinkStatus("arduino", False)
        took = time.monotonic() - t_ready
        assert 0.55 <= took <= 1.2                    # 逾時 0.6 秒才判定，不提早
        assert link.reopens == 1
        # 馬上重新開埠（不等 reconnect_interval），等 boot_wait 後重新握手
        assert wait_for(q, LinkStatus, timeout=2.0) == LinkStatus("arduino", True)
        assert dev.connections == 2
        assert time.monotonic() - t_ready - took < 0.6
    finally:
        link.close()
        dev.close()


def test_other_lines_do_not_count_as_alive():
    """卡住時就算收到別的整行，也只有 ACK,HELLO 算數（4.1 第 3 點）。"""
    dev, q = ProbeDevice("noise"), queue.Queue()
    link = probe_link(dev, q)
    try:
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", True)
        assert wait_for(q, LinkStatus, timeout=2.0) == LinkStatus("arduino", False)
        assert link.reopens == 1
    finally:
        link.close()
        dev.close()


def test_no_probe_when_interval_is_zero():
    dev, q = ProbeDevice("stuck"), queue.Queue()
    link = probe_link(dev, q, interval=0.0, timeout=0.0)   # MAX78000、或設定成 0
    try:
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", True)
        n = len(dev.hellos)
        time.sleep(1.0)
        assert len(dev.hellos) == n and link.reopens == 0 and dev.connections == 1
    finally:
        link.close()
        dev.close()


def test_nothing_sent_during_boot_wait():
    """開埠後的 boot_wait 期間 send() 不收（Mega 還在開機程式，收到資料會卡住，4.1）；
    第一個送出去的一定是握手的 HELLO，握手後才照常送。"""
    dev, q = ProbeDevice("ok"), queue.Queue()
    link = probe_link(dev, q, boot_wait=0.5)
    try:
        end = time.monotonic() + 2.0
        while link._ser is None and time.monotonic() < end:  # 等序列埠開好
            time.sleep(0.01)
        assert link._ser is not None
        assert link.send("LEVER,40\n") is False       # 遊戲邏輯這時要送的行直接丟掉
        assert link.send("STRIKE,1\n") is False
        assert wait_for(q, LinkStatus) == LinkStatus("arduino", True)
        assert dev.other == []                          # Mega 什麼都沒收到，第一行就是 HELLO
        assert link.send("STATE,300,0,0,IDLE,0,0\n") is True
        end = time.monotonic() + 1.0
        while not dev.other and time.monotonic() < end:
            time.sleep(0.01)
        assert dev.other == [b"STATE,300,0,0,IDLE,0,0"]
    finally:
        link.close()
        dev.close()


def test_handshake_timeout_reopens_port():
    """開埠後連握手都沒回（Mega 又重開、卡在開機程式）：探測開著時，握手超過逾時也重新開埠。"""
    dev, q = ProbeDevice("silent"), queue.Queue()
    link = probe_link(dev, q)
    try:
        end = time.monotonic() + 2.5
        while dev.connections < 2 and time.monotonic() < end:
            time.sleep(0.02)
        assert dev.connections >= 2 and link.reopens >= 1
        assert not any(isinstance(e, LinkStatus) for e in events(q))  # 從來沒握手成功
    finally:
        link.close()
        dev.close()


def test_handshake_waits_forever_without_probe():
    """探測關掉（MAX78000、設定成 0）時照舊：握手一直重送 HELLO，不重新開埠。"""
    dev, q = ProbeDevice("silent"), queue.Queue()
    link = probe_link(dev, q, interval=0.0, timeout=0.0)
    try:
        time.sleep(1.5)
        assert dev.connections == 1 and link.reopens == 0
        assert len(dev.hellos) >= 5                     # 每 0.2 秒一次
    finally:
        link.close()
        dev.close()
