"""假 Arduino：沒有實體炸彈時，用鍵盤假裝 Arduino。只用 Python 標準函式庫。

伺服器用 socket:// 連進來（pyserial 支援），程式跟接真的 Arduino 完全一樣：

    終端機 1：python tools/fake_arduino.py
    終端機 2：python server.py --arduino socket://127.0.0.1:7000

- 收到 HELLO 會自動回 ACK,HELLO（握手）。握手後伺服器每 2 秒送一次 HELLO 探測（PROTOCOL v0.5
  4.1），一樣自動回，但只印第一次（加 --show-state 全印）
- 收到的每一行都會印出來（STATE 只在內容改變時印，加 --show-state 全印）
- 收到 MAP 之後，每次收到 POS 就畫出地圖（@＝平台），代替點矩陣
- 鍵盤輸入：
    w / a / s / d   送 DIR,UP / LEFT / DOWN / RIGHT
    start／reset    DEBUG,START（開局）／DEBUG,RESET（回 IDLE）；伺服器要加 --debug
                    （正式的 START／RESET 只有 Unity 能送，PROTOCOL 4.8）
    fail <名稱>     FAIL,<自動編號>,<名稱>，例如 fail BUTTON（失誤 +1）
    solved <名稱>   SOLVED,<自動編號>,<名稱>，例如 solved BUTTON（按鈕解開）
    pot <0–100>     POT,<值>（同步鎖旋鈕），例如 pot 33
    aim             旋鈕對準這局的旋鈕目標（從收到的 CFG,SYNC 算）
    stuck           假裝 Mega 卡在開機程式：之後收到的都不理（不回 ACK,HELLO、不印），
                    伺服器約 5 秒後會重新開埠；重新連上時自動恢復（跟真的 Mega 開埠重開一樣）
    cut <1–5>       拔第 N 條線（紅黃綠藍白）：照收到的 CFG,WIRES 判，送 SOLVED／FAIL,<自動編號>,WIRES
                    （伺服器只在 DEFUSE 算；結尾開著時接著 solved FINAL＝鑰匙轉到 ON）
    其他任何文字    原封不動送出，例如 POT,50、FAIL,1,BUTTON（手打 seq 可以測重送）
    q               結束
"""

from __future__ import annotations

import argparse
import socket
import sys
import threading

from keys import Answers, Keys, MapView, StateFilter  # 同一個資料夾的 tools/keys.py

SHORTCUTS = {"w": "DIR,UP", "a": "DIR,LEFT", "s": "DIR,DOWN", "d": "DIR,RIGHT"}


class FakeArduino:
    def __init__(self, port: int, show_state: bool) -> None:
        self.states = StateFilter(show_state)
        self.view = MapView()
        self.targets = Answers()
        self.conn: socket.socket | None = None
        self.lock = threading.Lock()
        self.show_state = show_state
        self.stuck = False  # stuck 指令：假裝卡在開機程式
        self.srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        if sys.platform != "win32":
            # Linux（樹莓派）：關掉後 1 分鐘內重開也綁得到 7000（不然會 Address already in use）。
            # Windows 不設：那邊的 SO_REUSEADDR 會讓兩支同時綁同一個 port
            self.srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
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
            if self.stuck:
                self.stuck = False
                print("[fake_arduino] 伺服器重新開埠了（真的 Mega 會因此重開）：恢復正常")
            print("[fake_arduino] 伺服器已連上")
            self.read_loop(conn)
            with self.lock:
                self.conn = None
            print("[fake_arduino] 伺服器斷線，等它重連")

    def read_loop(self, conn: socket.socket) -> None:
        buf = b""
        hellos = 0  # 這次連線收到幾個 HELLO：第 1 個是握手，之後是每 2 秒的探測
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
                if self.stuck:
                    continue  # 卡在開機程式：什麼都不回
                if line == "HELLO":
                    hellos += 1
                    quiet = hellos > 1 and not self.show_state
                    self.send("ACK,HELLO", quiet=quiet)
                    if quiet:
                        continue
                self.targets.feed(line)
                if not self.states.should_print(line):
                    continue
                print(f"  <- {line}")
                picture = self.view.feed(line)  # 收到 POS 時畫出地圖，代替點矩陣
                if picture:
                    print(picture)
        conn.close()

    def send(self, line: str, quiet: bool = False) -> None:
        with self.lock:
            conn = self.conn
        if conn is None:
            print("[fake_arduino] 伺服器還沒連上，沒送出")
            return
        # 跟 Arduino 的 Serial.println() 一樣用 \r\n 結尾
        # 用 UTF-8 送：打中文可以模擬序列埠收到亂碼，測伺服器會不會回 ERR
        conn.sendall((line + "\r\n").encode("utf-8"))
        if not quiet:
            print(f"  -> {line}")


def main() -> None:
    ap = argparse.ArgumentParser(description="假 Arduino（給 server.py 用 socket:// 連線）")
    ap.add_argument("--port", type=int, default=7000)
    ap.add_argument("--show-state", action="store_true", help="每一行 STATE 都印（預設只印有變化的）")
    args = ap.parse_args()

    fake = FakeArduino(args.port, args.show_state)
    threading.Thread(target=fake.accept_loop, daemon=True).start()
    keys = Keys(SHORTCUTS, dynamic={"aim": lambda: fake.targets.aim("POT")},  # aim：旋鈕對準旋鈕目標
                cut=fake.targets.cut)  # cut N：拔第 N 條線，照 CFG,WIRES 判
    print("[fake_arduino] w/a/s/d＝方向鈕；stuck＝假裝卡在開機程式；" + keys.help)
    for text in sys.stdin:
        text = text.strip()
        if text == "q":
            break
        if text.lower() == "stuck":
            fake.stuck = True
            print("[fake_arduino] 假裝卡在開機程式：不回任何東西，等伺服器重新開埠（約 5 秒）")
            continue
        if text:
            line = keys.translate(text)
            if line is not None:
                fake.send(line)
    fake.srv.close()


if __name__ == "__main__":
    main()
