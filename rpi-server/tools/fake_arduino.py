"""假 Arduino：沒有實體炸彈時，用鍵盤假裝 Arduino。只用 Python 標準函式庫。

伺服器用 socket:// 連進來（pyserial 支援），程式跟接真的 Arduino 完全一樣：

    終端機 1：python tools/fake_arduino.py
    終端機 2：python server.py --arduino socket://127.0.0.1:7000

- 收到 HELLO 會自動回 ACK,HELLO（握手）
- 收到的每一行都會印出來（STATE 預設不印，加 --show-state 才印）
- 鍵盤輸入：
    w / a / s / d   送 DIR,UP / LEFT / DOWN / RIGHT
    其他任何文字    原封不動送出，例如 POT,50、SOLVED,1,BUTTON
    q               結束
"""

from __future__ import annotations

import argparse
import socket
import sys
import threading

SHORTCUTS = {"w": "DIR,UP", "a": "DIR,LEFT", "s": "DIR,DOWN", "d": "DIR,RIGHT"}


class FakeArduino:
    def __init__(self, port: int, show_state: bool) -> None:
        self.show_state = show_state
        self.conn: socket.socket | None = None
        self.lock = threading.Lock()
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.srv.bind(("127.0.0.1", port))
        self.srv.listen(1)
        print(f"[fake_arduino] 等伺服器連進來：socket://127.0.0.1:{port}")

    def accept_loop(self) -> None:
        while True:
            try:
                conn, _ = self.srv.accept()
            except OSError:
                return
            with self.lock:
                self.conn = conn
            print("[fake_arduino] 伺服器已連上")
            self.read_loop(conn)
            with self.lock:
                self.conn = None
            print("[fake_arduino] 伺服器斷線，等它重連")

    def read_loop(self, conn: socket.socket) -> None:
        buf = b""
        while True:
            try:
                data = conn.recv(1024)
            except OSError:
                break
            if not data:
                break
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("ascii", errors="replace").rstrip("\r")
                if line == "HELLO":
                    self.send("ACK,HELLO")
                if line.startswith("STATE") and not self.show_state:
                    continue
                print(f"  <- {line}")
        conn.close()

    def send(self, line: str) -> None:
        with self.lock:
            conn = self.conn
        if conn is None:
            print("[fake_arduino] 伺服器還沒連上，沒送出")
            return
        # 跟 Arduino 的 Serial.println() 一樣用 \r\n 結尾
        # 用 UTF-8 送：打中文可以模擬序列埠收到亂碼，測伺服器會不會回 ERR
        conn.sendall((line + "\r\n").encode("utf-8"))
        print(f"  -> {line}")


def main() -> None:
    ap = argparse.ArgumentParser(description="假 Arduino（給 server.py 用 socket:// 連線）")
    ap.add_argument("--port", type=int, default=7000)
    ap.add_argument("--show-state", action="store_true", help="也印出 STATE")
    args = ap.parse_args()

    fake = FakeArduino(args.port, args.show_state)
    threading.Thread(target=fake.accept_loop, daemon=True).start()
    print("[fake_arduino] w/a/s/d＝方向鈕，其他文字直接送出，q 結束")
    for text in sys.stdin:
        text = text.strip()
        if text == "q":
            break
        if text:
            fake.send(SHORTCUTS.get(text, text))
    fake.srv.close()


if __name__ == "__main__":
    main()
