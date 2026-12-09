"""假 Unity：沒開 Unity 時，用鍵盤假裝 PC 端。只用 Python 標準函式庫。

    python tools/fake_unity.py                    # 伺服器在同一台電腦
    python tools/fake_unity.py --host 172.20.10.14 # 伺服器在樹莓派上（熱點上的固定 IP）

- 一啟動就送 HELLO，收到的每一行都會印出來（STATE 只在內容改變時印，加 --show-state 全印）
- 收到 MAP 之後，每次收到 POS 就畫出地圖（@＝平台、T＝尖刺球、1／2＝線索、E＝出口）
- 鍵盤輸入：
    h               再送一次 HELLO
    start／reset    START,<自動編號>（開局）／RESET,<自動編號>（回 IDLE），跟 Unity 一樣（PROTOCOL 4.8）
    fail <名稱>     FAIL,<自動編號>,<名稱>，例如 fail TRAP
    solved <名稱>   SOLVED,<自動編號>,<名稱>，例如 solved UNLOCK
    lever <0–100>   LEVER,<值>（VR 拉桿），例如 lever 67
    aim             拉桿對準這局的拉桿目標（從收到的 CFG,SYNC 算）
    solved UNLOCK   VR 拉下出口的拉桿（結尾開著時，UNLOCK 階段才算）
    其他任何文字    原封不動送出，例如 LEVER,30
    q               結束
- SYNC 時伺服器每 200 ms 會重送 POT，只在數值改變時印（加 --show-state 全印）
- 自動編號照 Unity 的做法，從啟動時的 Unix 毫秒開始（PROTOCOL 4.4）：重開這支程式後
  編號一定比之前大，伺服器才不會把新的 START 當成上一局的。

注意：Unity 和這支程式都收 port 5006，同一台電腦一次只能開一個。
真的 Unity 開著時，可以加 --remote 當遙控器（不佔 5006、不送 HELLO，只把打的字送出去）。
遙控器模式的 start／reset 送 DEBUG,START／DEBUG,RESET（伺服器要加 --debug）：
如果送 START,<seq>，遙控器的編號（較晚啟動的 Unix 毫秒）會比 Unity 的大，
這局之後 Unity 送的事件都會被當成上一局的而忽略。
    python tools/fake_unity.py --remote
"""

from __future__ import annotations

import argparse
import socket
import sys
import threading
import time

from keys import Answers, Keys, MapView, StateFilter  # 同一個資料夾的 tools/keys.py


def main() -> None:
    ap = argparse.ArgumentParser(description="假 Unity（UDP）")
    ap.add_argument("--host", default="127.0.0.1", help="伺服器 IP")
    ap.add_argument("--server-port", type=int, default=5005)
    ap.add_argument("--listen-port", type=int, default=5006)
    ap.add_argument("--show-state", action="store_true", help="每一行 STATE 都印（預設只印有變化的）")
    ap.add_argument("--remote", action="store_true",
                    help="遙控器模式：不佔 5006、不送 HELLO，只送打的字（真的 Unity 開著時用）")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if hasattr(socket, "SIO_UDP_CONNRESET"):  # Windows：伺服器沒開時不要讓 recvfrom 出錯
        sock.ioctl(socket.SIO_UDP_CONNRESET, False)
    # 遙控器模式綁隨機 port：伺服器只會把回覆送到 HELLO 那一端的 5006，所以這裡收不到東西
    sock.bind(("0.0.0.0", 0 if args.remote else args.listen_port))
    server = (args.host, args.server_port)
    # seq 跟 Unity 一樣從現在的 Unix 毫秒開始；遙控器模式的 start／reset 改送 DEBUG,…
    targets = Answers()
    keys = Keys({"h": "HELLO"}, seq_start=int(time.time() * 1000), unity_start=not args.remote,
                dynamic={"aim": lambda: targets.aim("LEVER")})  # aim：拉桿對準這局的拉桿目標
    states = StateFilter(args.show_state)
    view = MapView()

    def send(line: str) -> None:
        # 用 UTF-8 送（Unity 的 Encoding.UTF8 也是這樣）：打中文可以測伺服器會不會回 ERR
        sock.sendto((line + "\n").encode("utf-8"), server)
        print(f"  -> {line}")

    def recv_loop() -> None:
        while True:
            try:
                data, _ = sock.recvfrom(2048)
            except ConnectionResetError:
                continue
            except OSError:
                return
            for line in data.decode("ascii", errors="replace").splitlines():
                targets.feed(line)
                if states.should_print(line):
                    print(f"  <- {line}")
                picture = view.feed(line)  # 收到 POS 時畫出地圖（@＝平台）
                if picture:
                    print(picture)

    if args.remote:
        print(f"[fake_unity] 遙控器模式：只送不收，伺服器 {args.host}:{args.server_port}")
        print("[fake_unity] " + keys.help)
    else:
        threading.Thread(target=recv_loop, daemon=True).start()
        print(f"[fake_unity] 伺服器 {args.host}:{args.server_port}，收 port {args.listen_port}")
        print("[fake_unity] h＝HELLO；" + keys.help)
        send("HELLO")
    for text in sys.stdin:
        text = text.strip()
        if text == "q":
            break
        if text:
            line = keys.translate(text)
            if line is not None:
                send(line)
    sock.close()


if __name__ == "__main__":
    main()
