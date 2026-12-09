"""各端連線：PC 走 UDP，Arduino／MAX78000 走 USB Serial。

每條連線開一條讀取執行緒，把收到的東西放進同一個 queue；
遊戲邏輯只在主迴圈（server.py）裡跑，所以不用處理鎖。

    讀取執行緒（UDP／Arduino／MAX78000）──▶ queue ──▶ 主迴圈 ──▶ game ──▶ send()
"""

from __future__ import annotations

import logging
import queue
import socket
import threading
import time
from dataclasses import dataclass

from .protocol import LineBuffer

log = logging.getLogger("io")

# 這些指令很頻繁，只在 --log-level DEBUG 時才印出來
QUIET_CMDS = ("STATE", "POT", "LEVER")


class _ProbeTimeout(Exception):
    """探測逾時：Arduino 太久沒回 ACK,HELLO（PROTOCOL v0.5 4.1）。"""


@dataclass(frozen=True)
class Received:
    """收到一行。addr 只有 UDP 才有（對方的 IP、port）。"""

    source: str
    line: str
    addr: tuple[str, int] | None = None


@dataclass(frozen=True)
class LinkStatus:
    """連線狀態改變。ready=True：握手完成；ready=False：斷線。"""

    source: str
    ready: bool


def _log_line(direction: str, name: str, line: str, quiet: bool = False) -> None:
    text = line.rstrip("\r\n")
    level = logging.DEBUG if quiet or text.startswith(QUIET_CMDS) else logging.INFO
    log.log(level, "%s %-8s %s", direction, name, text)


# ---------------------------------------------------------------------------
# PC（Unity）：Wi-Fi UDP
# ---------------------------------------------------------------------------


class UdpLink:
    """樹莓派收 listen_port，送到 PC 的 peer_port。

    PC 的 IP 不用設定：收到 HELLO 時由 server.py 呼叫 set_peer()，
    以來源位址當作 PC 位址（PROTOCOL 4.1）。
    """

    def __init__(
        self,
        name: str,
        listen_port: int,
        peer_port: int,
        events: queue.Queue,
        bind_host: str = "0.0.0.0",
    ) -> None:
        self.name = name
        self.peer_port = peer_port
        self.peer: tuple[str, int] | None = None
        self._events = events
        self._stop = threading.Event()
        self._sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        # Windows：對方的 port 沒開時，下一次 recvfrom() 會丟 ConnectionResetError，把它關掉
        if hasattr(socket, "SIO_UDP_CONNRESET"):
            self._sock.ioctl(socket.SIO_UDP_CONNRESET, False)
        self._sock.bind((bind_host, listen_port))
        self._sock.settimeout(0.5)
        self.port = self._sock.getsockname()[1]
        self._thread = threading.Thread(target=self._run, name=f"udp-{name}", daemon=True)

    def start(self) -> None:
        log.info("UDP 開始接收 port %d（%s）", self.port, self.name)
        self._thread.start()

    def set_peer(self, ip: str) -> None:
        peer = (ip, self.peer_port)
        if peer != self.peer:
            log.info("%s 位址設為 %s:%d", self.name, *peer)
        self.peer = peer

    def send(self, line: str) -> bool:
        """送給目前的 PC；還沒收到 HELLO（不知道 PC 在哪）時回傳 False。"""
        if self.peer is None:
            return False
        return self._sendto(self.peer, line)

    def reply(self, addr: tuple[str, int], line: str) -> bool:
        """回覆某個來源（例如 ERR），一樣送到它的 peer_port。"""
        return self._sendto((addr[0], self.peer_port), line)

    def _sendto(self, peer: tuple[str, int], line: str) -> bool:
        try:
            # 照理只會送 ASCII；萬一混進別的字元就換成 ?，不要讓伺服器因為一行字當掉
            self._sock.sendto(line.encode("ascii", errors="replace"), peer)
        except OSError as exc:
            log.warning("UDP 送出失敗（%s）：%s", self.name, exc)
            return False
        _log_line("->", self.name, line)
        return True

    def close(self) -> None:
        self._stop.set()
        self._sock.close()

    def _run(self) -> None:
        while not self._stop.is_set():
            try:
                data, addr = self._sock.recvfrom(2048)
            except socket.timeout:
                continue
            except ConnectionResetError:
                continue
            except OSError as exc:
                if self._stop.is_set():
                    break
                # 其他網路錯誤：記下來、稍等再收，不讓讀取執行緒結束
                log.warning("UDP 接收錯誤（%s）：%s", self.name, exc)
                self._stop.wait(0.2)
                continue
            # 一個封包通常是一行，但也容許一次送好幾行
            for line in data.decode("ascii", errors="replace").split("\n"):
                line = line.rstrip("\r")
                if line:
                    _log_line("<-", self.name, line)
                    self._events.put(Received(self.name, line, addr))


# ---------------------------------------------------------------------------
# Arduino／MAX78000：USB Serial
# ---------------------------------------------------------------------------


class SerialLink:
    """開序列埠、握手、斷線重連。

    url 可以是：
    - /dev/serial/by-id/...（樹莓派上的 Arduino）
    - COM5（Windows 上直接接 USB 的 Arduino）
    - socket://127.0.0.1:7000（tools/fake_arduino.py）

    handshake=True 時：開埠後等 boot_wait 秒（Arduino 開埠會自動重開機），
    每 hello_interval 秒送一次 HELLO，收到 ACK,HELLO 才算連上（PROTOCOL 4.1）。

    送出：send() 只把一行放進佇列，由送出執行緒依序寫出，**每行之間至少隔
    line_gap 秒**。Arduino 的硬體接收緩衝只有 64 bytes，115200 baud 約每 ms
    進 11.5 個字元；樹莓派一次送一大串（開局資料、HELLO 後補送整局）時，
    Arduino 的 loop() 只要一輪慢一點就會掉字。每行隔幾 ms，Arduino 每一輪
    只要收一行。（repo 審查 2026-11-19 #2）

    探測（PROTOCOL v0.5 4.1，probe_interval > 0 時，只給 Arduino 用）：握手完成後每
    probe_interval 秒送一次 HELLO（走同一個送出佇列），收到 ACK,HELLO 就記下時間、
    不交給 game.py。超過 probe_timeout 秒沒收到 ACK,HELLO（從握手完成算起）＝Mega 卡在
    開機程式：停送（丟掉佇列）、關掉序列埠、馬上重新開，之後照開埠流程（等 boot_wait、
    HELLO、握手），game.py 收到 LinkStatus 斷線／連上，連上時補送整局。
    探測的 HELLO／ACK,HELLO 每 2 秒一次，只在 --log-level DEBUG 時印。

    開埠後的 boot_wait 期間 send() 一律不收（回傳 False）：Mega 剛重開、還在開機程式，
    這時收到任何資料都可能卡住（4.1「這段時間什麼都不送」）。遊戲邏輯在這段時間要送的行
    （LEVER、STRIKE、開局資料……）直接丟掉，握手完成後 game.py 會補送整局。
    探測開著時，握手（送 HELLO 起）超過 probe_timeout 秒還沒收到 ACK,HELLO，也當作卡住、
    重新開埠：開埠時 Mega 又重開了一次（例如電壓不穩），握手的 HELLO 每秒一行會讓它一直卡著。
    """

    def __init__(
        self,
        name: str,
        url: str,
        baudrate: int,
        events: queue.Queue,
        handshake: bool = True,
        boot_wait: float = 2.0,
        hello_interval: float = 1.0,
        reconnect_interval: float = 1.0,
        line_gap: float = 0.0,
        probe_interval: float = 0.0,
        probe_timeout: float = 0.0,
    ) -> None:
        import serial  # pyserial；放在這裡，讓沒裝 pyserial 也能跑其他測試

        self._serial_mod = serial
        self.name = name
        self.url = url
        self.baudrate = baudrate
        self.handshake = handshake
        self.boot_wait = boot_wait
        self.hello_interval = hello_interval
        self.reconnect_interval = reconnect_interval
        self.line_gap = line_gap
        self.probe_interval = probe_interval  # 0＝不探測（MAX78000、測試）
        self.probe_timeout = probe_timeout
        self.ready = False
        self.reopens = 0  # 因為探測逾時重新開埠的次數（log、測試用）
        self._booting = False  # 開埠後、送出第一個握手 HELLO 之前（boot_wait）：什麼都不送
        self._events = events
        self._ser = None
        # 送出佇列：(一行, 是不是探測)；探測的 HELLO 只在 DEBUG 印
        self._outq: queue.Queue[tuple[str, bool]] = queue.Queue()
        self._stop = threading.Event()
        self._thread = threading.Thread(target=self._run, name=f"serial-{name}", daemon=True)
        self._writer = threading.Thread(target=self._write_loop, name=f"serial-{name}-tx",
                                        daemon=True)

    def start(self) -> None:
        self._thread.start()
        self._writer.start()

    def send(self, line: str, quiet: bool = False) -> bool:
        """放進送出佇列；序列埠沒開、或開埠後還在 boot_wait 時回傳 False（丟掉）。
        quiet：只在 DEBUG 印（探測用）。"""
        if self._ser is None or self._booting:
            return False
        self._outq.put((line, quiet))
        return True

    def close(self) -> None:
        self._stop.set()
        self._thread.join(timeout=1.0)
        self._writer.join(timeout=1.0)

    # --- 送出執行緒 ---

    def _write_loop(self) -> None:
        while not self._stop.is_set():
            try:
                line, quiet = self._outq.get(timeout=0.1)
            except queue.Empty:
                continue
            ser = self._ser
            if ser is None:
                log.debug("%s 已斷線，丟掉：%s", self.name, line.strip())
                continue
            try:
                ser.write(line.encode("ascii", errors="replace"))
            except (self._serial_mod.SerialException, OSError) as exc:
                log.warning("%s 送出失敗：%s", self.name, exc)
                continue
            except Exception:  # noqa: BLE001 — 送出執行緒不能因為沒想到的錯誤結束
                log.exception("%s 送出時發生錯誤", self.name)
                continue
            _log_line("->", self.name, line, quiet)
            if self.line_gap > 0:
                self._stop.wait(self.line_gap)

    def _drop_pending(self) -> None:
        """斷線時丟掉還沒送的行：重連後 Arduino 已經重開機，game.py 會重新補送。"""
        while True:
            try:
                self._outq.get_nowait()
            except queue.Empty:
                return

    # --- 讀取執行緒 ---

    def _run(self) -> None:
        serial = self._serial_mod
        warned = False
        while not self._stop.is_set():
            try:
                ser = serial.serial_for_url(self.url, baudrate=self.baudrate, timeout=0.1)
            except (serial.SerialException, OSError, ValueError) as exc:
                if not warned:  # 一直連不上時只提醒一次，重試照常進行
                    log.warning("%s 打不開 %s：%s（每 %.0f 秒重試）",
                                self.name, self.url, exc, self.reconnect_interval)
                    warned = True
                self._stop.wait(self.reconnect_interval)
                continue
            warned = False
            log.info("%s 已開啟 %s", self.name, self.url)
            self._booting = self.handshake  # 先擋住，再讓 send() 看得到這個序列埠
            self._ser = ser
            reopen_now = False
            try:
                self._session(ser)
            except _ProbeTimeout as exc:
                # Mega 卡在開機程式（PROTOCOL v0.5 4.1）：關埠後馬上重新開，開埠會讓 Mega 重開
                log.warning("%s %s：停送、重新開埠（第 %d 次）", self.name, exc, self.reopens + 1)
                self.reopens += 1
                reopen_now = True
            except (serial.SerialException, OSError) as exc:
                log.warning("%s 斷線：%s", self.name, exc)
            except Exception:  # noqa: BLE001 — 沒想到的錯誤也只重連，不讓讀取執行緒結束
                log.exception("%s 讀取時發生錯誤，關閉後重連", self.name)
            finally:
                self._ser = None
                self._booting = False
                self._drop_pending()
                try:
                    ser.close()
                except Exception:  # noqa: BLE001 — 關閉時的錯誤不重要
                    pass
                if self.ready:
                    self.ready = False
                    self._events.put(LinkStatus(self.name, False))
            if not reopen_now:
                self._stop.wait(self.reconnect_interval)

    def _session(self, ser) -> None:
        buf = LineBuffer()
        next_hello = time.monotonic() + self.boot_wait
        probing = self.handshake and self.probe_interval > 0
        next_probe = last_ack = 0.0
        hello_since: float | None = None  # 第一個握手 HELLO 送出的時間
        if not self.handshake:
            self._set_ready()
        while not self._stop.is_set():
            now = time.monotonic()
            if not self.ready:
                if now >= next_hello:
                    if hello_since is None:
                        hello_since = now
                        self._booting = False  # boot_wait 結束：從這個 HELLO 開始可以送
                    self.send("HELLO\n")
                    next_hello = now + self.hello_interval
                if probing and hello_since is not None and now - hello_since > self.probe_timeout:
                    raise _ProbeTimeout(f"握手 {now - hello_since:.1f} 秒沒收到 ACK,HELLO")
            if probing and self.ready:
                if now - last_ack > self.probe_timeout:
                    raise _ProbeTimeout(f"{now - last_ack:.1f} 秒沒收到 ACK,HELLO")
                if now >= next_probe:
                    self.send("HELLO\n", quiet=True)
                    next_probe = now + self.probe_interval
            data = ser.read(ser.in_waiting or 1)  # 最多等 timeout（0.1 秒）
            if not data:
                continue
            for line in buf.feed(data):
                is_ack = line.strip() == "ACK,HELLO"
                _log_line("<-", self.name, line, quiet=is_ack and self.ready)
                if not is_ack:
                    # 收到別的行不算 Arduino 活著（卡在開機程式時可能吐出不成行的位元組，4.1）
                    self._events.put(Received(self.name, line))
                    continue
                if not self.ready:
                    self._set_ready()
                    # 探測從握手完成開始：第一次 HELLO 在 probe_interval 之後送
                    next_probe = time.monotonic() + self.probe_interval
                # 握手後的 ACK,HELLO 是探測的回覆：只記時間，不交給 game.py
                last_ack = time.monotonic()
        # Arduino 在遊戲中重開機時序列埠不會斷，這裡察覺不到；正常重開時 Arduino 會主動送
        # HELLO（PROTOCOL v0.3），照一般訊息交給 game.py 補送整局。重開後卡在開機程式、
        # 送不出 HELLO 時，靠上面的探測逾時重新開埠（v0.5）。

    def _set_ready(self) -> None:
        self.ready = True
        log.info("%s 握手完成", self.name)
        self._events.put(LinkStatus(self.name, True))
