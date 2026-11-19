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
