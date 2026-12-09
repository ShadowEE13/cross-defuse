"""伺服器整體測試：收到非 ASCII、亂碼或處理時出錯，都要回 ERR 並繼續執行。

用本機 socket 假裝 PC（UDP）和 Arduino（TCP，伺服器用 socket:// 連），不需要硬體。
"""

import random
import socket
import threading
import time

import pytest

from crossdefuse import mapgen, puzzles
from server import Server, err_line


def test_err_line_keeps_only_printable_ascii():
    assert err_line("foo") == "ERR,foo\n"
    assert err_line("BAD LINE\r\n") == "ERR,BAD_LINE\n"
    assert err_line("中文") == "ERR,??\n"
    assert err_line("��X\x00") == "ERR,??X?\n"
    assert err_line("") == "ERR,_\n"
    assert len(err_line("A" * 200)) == len("ERR,") + 64 + 1
    line = err_line("DIR,上,é\t\x7f")
    assert line.isascii() and all(32 < ord(c) < 127 for c in line.rstrip("\n"))


# ---------------------------------------------------------------------------
# 以下需要 pyserial（伺服器用它的 socket:// 連假 Arduino）
# ---------------------------------------------------------------------------


class FakeArduino:
    """最陽春的假 Arduino：連上時像真的 Arduino ① 一樣先送開機的 HELLO；
    收到 HELLO 回 ACK,HELLO，其他收到的行存起來。
    伺服器重新開埠時可以再連進來（connections 加 1，像 Mega 開埠重開）。
    stuck=True：假裝卡在開機程式，什麼都不回、不記，直到伺服器重新連進來。"""

    def __init__(self) -> None:
        self.srv = socket.socket()
        self.srv.bind(("127.0.0.1", 0))
        self.srv.listen(1)
        self.port = self.srv.getsockname()[1]
        self.conn: socket.socket | None = None
        self.lines: list[str] = []
        self.ready = threading.Event()
        self.connections = 0
        self.stuck = False
        threading.Thread(target=self._accept, daemon=True).start()

    def _accept(self) -> None:
        while True:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                return
            self.connections += 1
            self.stuck = False
            threading.Thread(target=self._run, args=(conn,), daemon=True).start()

    def _run(self, conn) -> None:
        self.conn = conn
        # 開埠時 Arduino 重開機，bootloader 跑完、setup() 結束才送 HELLO（實際約 1–2 秒）。
        # 不能一連上就送：pyserial 開 socket:// 時會清掉輸入緩衝，太早送的會被丟掉
        time.sleep(0.3)
        conn.sendall(b"HELLO\r\n")
        buf = b""
        while True:
            try:
                data = conn.recv(256)
            except OSError:
                return
            if not data:
                return
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                if self.stuck:
                    continue  # 卡在開機程式：什麼都不回
                line = raw.decode("latin-1")
                if line == "HELLO":
                    conn.sendall(b"ACK,HELLO\r\n")
                    self.ready.set()
                else:
                    self.lines.append(line)

    def send_raw(self, data: bytes) -> None:
        assert self.conn is not None
        self.conn.sendall(data)

    def wait_line(self, prefix: str, timeout: float = 3.0) -> str:
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for i, line in enumerate(self.lines):
                if line.startswith(prefix):
                    return self.lines.pop(i)
            time.sleep(0.02)
        raise AssertionError(f"{timeout} 秒內 Arduino 沒收到 {prefix}…（收到：{self.lines}）")

    def close(self) -> None:
        if self.conn:
            self.conn.close()
        self.srv.close()


def start_server(game: dict | None = None, debug: bool = False, seed: int | None = None,
                 arduino: dict | None = None):
    """開一台真的 Server（UDP＋socket:// 假 Arduino），回傳 (srv, th, ard, pc_send, pc_recv, close)。
    arduino：額外的 serial.arduino 設定（例如探測的間隔、逾時）。"""
    pytest.importorskip("serial")
    ard = FakeArduino()
    pc = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    pc.bind(("127.0.0.1", 0))
    pc.settimeout(3.0)
    cfg = {
        "network": {"listen_port": 0, "pc_port": pc.getsockname()[1]},
        "serial": {"arduino": {"port": f"socket://127.0.0.1:{ard.port}", "boot_wait_sec": 0.1,
                               **(arduino or {})}},
        "game": game or {},
        # 整合測試沿用五個模組都開的開局資料（摩斯碼開）；demo 設定（關，也是程式預設）在 test_game 測
        "features": {"morse": True},
    }
    srv = Server(cfg, None, debug=debug, seed=seed)
    th = threading.Thread(target=srv.run, daemon=True)
    th.start()
    assert ard.ready.wait(3.0), "伺服器沒有跟假 Arduino 握手"

    def pc_send(data: bytes) -> None:
        pc.sendto(data, ("127.0.0.1", srv.udp.port))

    def pc_recv(keep_state: bool = False) -> bytes:
        """收下一個封包；握手後每 200 ms 會有 STATE，預設跳過。"""
        while True:
            data = pc.recvfrom(256)[0]
            if keep_state or not data.startswith(b"STATE,"):
                return data

    def close() -> None:
        srv.stop()
        th.join(timeout=2.0)
        pc.close()
        ard.close()

    return srv, th, ard, pc_send, pc_recv, close


@pytest.fixture
def running():
    *parts, close = start_server()
    yield tuple(parts)
    close()


def wait_arduino_settled(srv, ard, timeout: float = 3.0) -> None:
    """開局前先等 Arduino 這條線完全穩定：開機 HELLO 已經回過 ACK、序列埠握手也完成了。

    兩件事的先後不一定（電腦忙的時候，開機 HELLO 可能比握手的 ACK 先到）。開局後才完成的話，
    伺服器會照 PROTOCOL 4.1 補送整局（STAGE,EXPLORE……），測試就分不出是哪一批。
    """
    assert ard.wait_line("ACK,HELLO", timeout) == "ACK,HELLO"
    end = time.monotonic() + timeout
    while not srv.game.arduino_ready and time.monotonic() < end:
        time.sleep(0.02)
    assert srv.game.arduino_ready


def assert_alive(th, pc_send, pc_recv):
    """伺服器還活著：主迴圈還在跑，而且 HELLO 還會回 ACK,HELLO。"""
    assert th.is_alive()
    pc_send(b"HELLO\n")
    assert pc_recv() == b"ACK,HELLO\n"


def test_udp_non_ascii_gets_err_and_server_survives(running):
    srv, th, ard, pc_send, pc_recv = running
    pc_send(b"HELLO\n")
    assert pc_recv() == b"ACK,HELLO\n"

    pc_send("中文\n".encode("utf-8"))  # Unity 用 Encoding.UTF8 送錯字
    reply = pc_recv()
    assert reply.startswith(b"ERR,?") and reply.isascii()

    pc_send("DIR,上\n".encode("utf-8"))  # 指令對、參數是中文
    reply = pc_recv()
    assert reply.startswith(b"ERR,DIR,?") and reply.isascii()

    pc_send(b"\xff\xfe\x80\n")  # 純亂碼位元組
    assert pc_recv() == b"ERR,???\n"

    assert_alive(th, pc_send, pc_recv)


def test_serial_garbage_gets_err_and_server_survives(running):
    srv, th, ard, pc_send, pc_recv = running
    # Arduino 開埠重開機、鮑率不對時常見的亂碼
    ard.send_raw(b"\xff\xfe\x00\x80\r\n")
    assert ard.wait_line("ERR,") == "ERR,????"
    ard.send_raw("中文\r\n".encode("utf-8"))
    line = ard.wait_line("ERR,")
    assert line.startswith("ERR,?") and line.isascii()

    ard.send_raw(b"foo\r\n")  # 序列埠這條也還正常
    assert ard.wait_line("ERR,") == "ERR,foo"

    assert_alive(th, pc_send, pc_recv)


def test_exception_in_game_does_not_stop_server(running):
    srv, th, ard, pc_send, pc_recv = running
    original = srv.game.handle

    def handle(source, msg, now):
        if msg.cmd == "BOOM":
            raise RuntimeError("模擬 game.py 裡沒想到的錯誤")
        return original(source, msg, now)

    srv.game.handle = handle
    pc_send(b"BOOM\n")
    time.sleep(0.1)
    assert_alive(th, pc_send, pc_recv)


def test_arduino_boot_hello_handshake(running):
    """兩個方向的握手都要完成（PR #10 review）：
    Arduino 開機送 HELLO → 樹莓派回 ACK,HELLO；樹莓派送 HELLO → Arduino 回 ACK,HELLO。"""
    srv, th, ard, pc_send, pc_recv = running
    assert ard.wait_line("ACK,HELLO") == "ACK,HELLO"   # 樹莓派回了 Arduino 的開機 HELLO
    assert ard.ready.is_set()                          # 樹莓派也送了自己的 HELLO
    end = time.monotonic() + 3.0
    while not srv.game.arduino_ready and time.monotonic() < end:
        time.sleep(0.02)
    assert srv.game.arduino_ready                      # 序列埠握手完成
    assert_alive(th, pc_send, pc_recv)


# ---------------------------------------------------------------------------
# 遊戲流程（v0.4：Unity 送 START 開局、倒數、失誤、seq、GAME_OVER、OVER 時補抓、RESET）
# ---------------------------------------------------------------------------


def recv_until(pc_recv, want: bytes, keep_state=False, limit=40) -> list[bytes]:
    """一直收到 want 開頭的封包為止，回傳一路收到的封包。"""
    got = []
    for _ in range(limit):
        data = pc_recv(keep_state)
        got.append(data)
        if data.startswith(want):
            return got
    raise AssertionError(f"沒收到 {want!r}：{got}")


def test_full_round_over_sockets():
    # 不加 --debug：正式開局由 Unity 送 START,<seq>（PROTOCOL 4.8）
    srv, th, ard, pc_send, pc_recv, close = start_server(game={"time_limit_sec": 2}, seed=1)
    # --seed 1 的第一局（伺服器的 rng 是 Random(1)，開局時先抽地圖、再出題）
    rng = random.Random(1)
    m = mapgen.generate(rng, n_clues=2)
    cfg = [",".join(map(str, ("CFG", *a))) for a in puzzles.generate(rng).cfg_args()]
    setup = [b"MODULES,15\n", *[(c + "\n").encode() for c in cfg], (m.to_map_line() + "\n").encode()]
    sx, sy = m.start
    try:
        wait_arduino_settled(srv, ard)
        pc_send(b"HELLO\n")
        assert pc_recv() == b"ACK,HELLO\n"
        # 握手後就廣播 IDLE 的 STATE（PROTOCOL 4.3）
        assert recv_until(pc_recv, b"STATE,", keep_state=True)[-1] == b"STATE,2,0,0,IDLE,0,0\n"
        assert ard.wait_line("STATE,") == "STATE,2,0,0,IDLE,0,0"

        pc_send(b"START,1795680000123\n")  # Unity 的 seq 是啟動時的 Unix 毫秒
        assert pc_recv() == b"ACK,1795680000123\n"
        # 開局資料：MODULES → CFG,SERIAL → BUTTON → MORSE → SYNC → WIRES → MAP → POS（PROTOCOL 4.2）
        assert [pc_recv() for _ in range(len(setup))] == setup
        assert pc_recv() == f"POS,{sx},{sy}\n".encode()
        assert pc_recv() == b"GAME_START,2\n"
        assert ard.wait_line("MODULES,") == "MODULES,15"
        assert [ard.wait_line("CFG,") for _ in cfg] == cfg
        assert ard.wait_line("MAP,") == m.to_map_line()
        assert ard.wait_line("POS,") == f"POS,{sx},{sy}"
        assert ard.wait_line("GAME_START,") == "GAME_START,2"

        # 方向鈕：起點在最下面一列，往上一定走得動 → 兩端都收到 POS（PROTOCOL 4.5）
        ard.send_raw(b"DIR,UP\r\n")
        assert pc_recv() == f"POS,{sx},{sy - 1}\n".encode()
        assert ard.wait_line("POS,") == f"POS,{sx},{sy - 1}"

        ard.send_raw(b"FAIL,1,BUTTON\r\n")
        assert ard.wait_line("ACK,1") == "ACK,1"
        assert ard.wait_line("STRIKE,") == "STRIKE,1"
        ard.send_raw(b"FAIL,1,BUTTON\r\n")  # 同一個 seq 重送：只回 ACK
        assert ard.wait_line("ACK,1") == "ACK,1"
        time.sleep(0.2)
        assert not any(line.startswith("STRIKE,") for line in ard.lines)
        # PC 的 STATE 失誤數變成 1（socket 裡可能還排著失誤前的 STATE，往後找）
        assert any(b",1,0,EXPLORE," in pc_recv(True) for _ in range(20))

        # 2 秒到：GAME_OVER 對 PC 連送 3 次、Arduino 1 次
        got = recv_until(pc_recv, b"GAME_OVER,", limit=200)
        assert got[-1] == b"GAME_OVER,LOSE,TIME\n"
        assert pc_recv() == b"GAME_OVER,LOSE,TIME\n"
        assert pc_recv() == b"GAME_OVER,LOSE,TIME\n"
        assert ard.wait_line("GAME_OVER,") == "GAME_OVER,LOSE,TIME"
        # OVER 時 STATE 照常廣播，秒數停在 0
        assert any(pc_recv(True) == f"STATE,0,1,0,OVER,{sx},{sy - 1}\n".encode() for _ in range(20))

        # Unity 漏收 GAME_OVER 時用 HELLO 補抓（PROTOCOL 4.1、4.3）
        pc_send(b"HELLO\n")
        assert [pc_recv() for _ in range(len(setup) + 6)] == [
            b"ACK,HELLO\n", *setup,
            f"POS,{sx},{sy - 1}\n".encode(),  # 補送的是平台現在的位置
            b"STAGE,OVER\n",
            b"GAME_OVER,LOSE,TIME\n", b"GAME_OVER,LOSE,TIME\n", b"GAME_OVER,LOSE,TIME\n"]
        assert th.is_alive()
    finally:
        close()


def test_reset_over_sockets(running):
    """RESET：回 ACK，不送 GAME_OVER，改送 STAGE,IDLE＋IDLE 的 STATE 給兩端（PROTOCOL 4.8）。"""
    srv, th, ard, pc_send, pc_recv = running
    wait_arduino_settled(srv, ard)
    pc_send(b"HELLO\n")
    assert pc_recv() == b"ACK,HELLO\n"
    pc_send(b"START,1000\n")
    got = [pc_recv() for _ in range(10)]  # ACK、MODULES、5 行 CFG、MAP、POS、GAME_START
    assert got[:3] == [b"ACK,1000\n", b"MODULES,15\n", got[2]] and got[2].startswith(b"CFG,SERIAL,")
    assert got[-1] == b"GAME_START,300\n"
    assert got[-3].startswith(b"MAP,8,8,") and got[-2].startswith(b"POS,")
    assert ard.wait_line("GAME_START,") == "GAME_START,300"
    pc_send(b"START,1000\n")              # 重送的 START：只回 ACK，不會再開一局
    assert pc_recv() == b"ACK,1000\n"
    ard.lines.clear()                      # 開局前 IDLE 的 STATE 不要被下面誤認
    pc_send(b"RESET,1001\n")
    assert pc_recv() == b"ACK,1001\n"
    assert pc_recv() == b"STAGE,IDLE\n"
    assert any(pc_recv(True) == b"STATE,300,0,0,IDLE,0,0\n" for _ in range(10))
    assert ard.wait_line("STAGE,") == "STAGE,IDLE"
    assert ard.wait_line("STATE,300,0,0,IDLE") == "STATE,300,0,0,IDLE,0,0"
    assert srv.game.stage == "IDLE"
    assert not any(line.startswith("GAME_OVER") for line in ard.lines)
    assert_alive(th, pc_send, pc_recv)


def test_bad_event_from_arduino_gets_err(running):
    srv, th, ard, pc_send, pc_recv = running
    ard.send_raw(b"FAIL,abc,BUTTON\r\n")  # 格式對、seq 不是整數：game.py 擋下 → ERR
    assert ard.wait_line("ERR,") == "ERR,FAIL,abc,BUTTON"
    assert_alive(th, pc_send, pc_recv)


def test_debug_start_ignored_without_flag(running):
    srv, th, ard, pc_send, pc_recv = running
    pc_send(b"HELLO\n")
    assert pc_recv() == b"ACK,HELLO\n"
    pc_send(b"DEBUG,START\n")
    time.sleep(0.3)
    assert srv.game.stage == "IDLE"


def test_win_over_sockets():
    """一局從頭到尾贏：走到 E、解完按鈕和摩斯 → SYNC → POT 轉給 PC 並每 200 ms 重送、
    LEVER 轉給 Arduino（同值只轉一次）→ 兩邊對準 1.5 秒 → 兩端都收到 STAGE,DEFUSE（④）
    → 拔對線 → GAME_OVER,WIN,DEFUSED（⑤，結尾關掉）。"""
    srv, th, ard, pc_send, pc_recv, close = start_server(game={"move_time_ms": 50}, seed=3)
    rng = random.Random(3)
    m = mapgen.generate(rng, n_clues=2)
    p = puzzles.generate(rng)
    pot, lever = round(p.sync_knob * 100 / 9), round(p.sync_lever * 100 / 9)
    try:
        wait_arduino_settled(srv, ard)
        pc_send(b"HELLO\n")
        assert pc_recv() == b"ACK,HELLO\n"
        pc_send(b"START,1795680000123\n")
        recv_until(pc_recv, b"GAME_START,")
        assert ard.wait_line("CFG,SYNC,") == f"CFG,SYNC,{p.sync_knob},{p.sync_lever}"
        assert ard.wait_line("POS,") == "POS,%d,%d" % m.start  # 開局資料裡的起點

        # 還在 EXPLORE：POT／LEVER 一律忽略
        ard.send_raw(f"POT,{pot}\r\n".encode())
        pc_send(f"LEVER,{lever}\n".encode())

        # 照最短路線走到 E（尖刺球格也能走，v0.4）；每步等移動時間結束
        path = mapgen.safe_path(m, m.start, m.exit) or [m.start, m.exit]
        names = {(0, -1): "UP", (0, 1): "DOWN", (-1, 0): "LEFT", (1, 0): "RIGHT"}
        for (x0, y0), (x1, y1) in zip(path, path[1:]):
            ard.send_raw(f"DIR,{names[(x1 - x0, y1 - y0)]}\r\n".encode())
            assert ard.wait_line("POS,") == f"POS,{x1},{y1}"
            time.sleep(0.08)
        ard.send_raw(b"SOLVED,1,BUTTON\r\n")
        assert ard.wait_line("ACK,1") == "ACK,1"
        assert srv.game.stage == "EXPLORE"                  # 摩斯還沒解（測試設定 morse 預設開）
        assert ard.lines.count(f"LEVER,{lever}") == 0
        ard.send_raw(b"SOLVED,2,MORSE\r\n")
        assert ard.wait_line("STAGE,SYNC") == "STAGE,SYNC"
        recv_until(pc_recv, b"STAGE,SYNC", limit=80)

        # POT：立刻轉給 PC，之後每次 STATE 後面都會重送
        ard.send_raw(f"POT,{pot}\r\n".encode())
        got = recv_until(pc_recv, b"POT,", keep_state=True)
        assert got[-1] == f"POT,{pot}\n".encode()
        nxt = [pc_recv(True) for _ in range(4)]             # STATE、POT、STATE、POT
        assert nxt.count(f"POT,{pot}\n".encode()) == 2
        assert srv.game.stage == "SYNC"                      # 只有旋鈕對準：不會解

        # LEVER：轉給 Arduino；Unity 每 200 ms 重送同一個值，Arduino 只收到一次
        for _ in range(3):
            pc_send(f"LEVER,{lever}\n".encode())
            time.sleep(0.05)
        assert ard.wait_line("LEVER,") == f"LEVER,{lever}"

        # 兩邊都對準 1.5 秒 → DEFUSE
        assert ard.wait_line("STAGE,DEFUSE", timeout=3.0) == "STAGE,DEFUSE"
        recv_until(pc_recv, b"STAGE,DEFUSE", limit=80)
        assert not any(line.startswith("LEVER,") for line in ard.lines)
        assert any(b",0,7,DEFUSE," in pc_recv(True) for _ in range(20))   # 1＋2＋4
        assert srv.game.solved_mask == 7 and th.is_alive()

        # ⑤ 拔對線（測試設定的 features.finale 預設關）→ 直接贏：PC 連送 3 次、Arduino 1 次
        ard.send_raw(b"SOLVED,3,WIRES\r\n")
        assert ard.wait_line("ACK,3") == "ACK,3"
        assert ard.wait_line("GAME_OVER,") == "GAME_OVER,WIN,DEFUSED"
        got = recv_until(pc_recv, b"GAME_OVER,", limit=80)
        assert got[-1] == b"GAME_OVER,WIN,DEFUSED\n"
        assert [pc_recv() for _ in range(2)] == [b"GAME_OVER,WIN,DEFUSED\n"] * 2
        assert any(b",0,15,OVER," in pc_recv(True) for _ in range(20))    # 1＋2＋4＋8
        assert th.is_alive()
    finally:
        close()


# --- v0.5 Arduino 卡在開機程式：探測逾時 → 重新開埠 → 補送整局（PROTOCOL 4.1）---------------


def test_stuck_arduino_is_reopened_and_resynced_while_pc_countdown_goes_on():
    srv, th, ard, pc_send, pc_recv, close = start_server(
        seed=1, arduino={"probe_interval_sec": 0.2, "probe_timeout_sec": 0.6})
    try:
        wait_arduino_settled(srv, ard)
        pc_send(b"HELLO\n")
        assert pc_recv() == b"ACK,HELLO\n"
        pc_send(b"START,1795680000123\n")
        recv_until(pc_recv, b"GAME_START,")
        assert ard.wait_line("GAME_START,") == "GAME_START,300"
        ard.send_raw(b"FAIL,1,BUTTON\r\n")                     # 卡住前先失誤 1 次
        assert ard.wait_line("STRIKE,") == "STRIKE,1"
        # PC 的 socket 裡可能還排著失誤前的 STATE：收到有失誤的那一包為止
        assert any(b",1,0,EXPLORE," in pc_recv(True) for _ in range(20))

        ard.lines.clear()                                        # 之後只看重新開埠後收到的
        ard.stuck = True                                         # Mega 重開後卡在開機程式
        t0 = time.monotonic()
        states = []
        while ard.connections < 2 and time.monotonic() - t0 < 3.0:
            data = pc_recv(True)
            if data.startswith(b"STATE,"):
                states.append((time.monotonic(), data))
        assert ard.connections == 2, "探測逾時後應該重新開埠"
        assert 0.5 <= time.monotonic() - t0 <= 2.0
        assert srv.serials["arduino"].reopens == 1

        # 重新開埠、握手後，Arduino 收到整局資料（開局資料、STAGE、STATE）
        assert ard.wait_line("MODULES,") == "MODULES,15"                  # 測試設定沒關摩斯碼
        assert ard.wait_line("MAP,").startswith("MAP,8,8,")
        assert ard.wait_line("STAGE,") == "STAGE,EXPLORE"
        state = ard.wait_line("STATE,")
        assert ",1,0,EXPLORE," in state                          # 失誤 1 次、階段不變

        # 這段時間 PC 的倒數沒中斷：STATE 一直來、秒數沒有跳回、失誤數不變
        gaps = [b[0] - a[0] for a, b in zip(states, states[1:])]
        assert states and max(gaps) < 0.6
        assert all(b",1,0,EXPLORE," in d for _, d in states)
        assert srv.game.stage == "EXPLORE" and srv.game.strikes == 1 and th.is_alive()
    finally:
        close()


def test_probe_settings_defaults_and_warning():
    import logging

    from server import probe_settings

    class Grab(logging.Handler):
        def __init__(self):
            super().__init__(logging.WARNING)
            self.msgs = []

        def emit(self, record):
            self.msgs.append(record.getMessage())

    grab = Grab()
    logging.getLogger("server").addHandler(grab)
    try:
        assert probe_settings({}) == (2.0, 5.0)
        assert grab.msgs == []
        assert probe_settings({"probe_interval_sec": 0}) == (0.0, 0.0)   # 0＝不探測
        assert len(grab.msgs) == 1
        assert probe_settings({"probe_interval_sec": 2, "probe_timeout_sec": 4}) == (2.0, 4.0)
        assert len(grab.msgs) == 2 and "2 倍" in grab.msgs[-1]           # 逾時不到間隔 2 倍：警告
        probe_settings({"probe_interval_sec": 2, "probe_timeout_sec": 5})
        assert len(grab.msgs) == 2
    finally:
        logging.getLogger("server").removeHandler(grab)
