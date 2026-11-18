"""假 Unity：沒開 Unity 時，用鍵盤假裝 PC 端。只用 Python 標準函式庫。

    python tools/fake_unity.py                    # 伺服器在同一台電腦
    python tools/fake_unity.py --host 192.168.x.x # 伺服器在樹莓派上

- 一啟動就送 HELLO，收到的每一行都會印出來（STATE 預設不印，加 --show-state 才印）
- 鍵盤輸入：
    h               再送一次 HELLO
    其他任何文字    原封不動送出，例如 LEVER,30、SOLVED,1,EXIT
    q               結束

注意：Unity 和這支程式都收 port 5006，同一台電腦一次只能開一個。
"""

from __future__ import annotations

import argparse
import socket
import sys
import threading


def main() -> None:
    ap = argparse.ArgumentParser(description="假 Unity（UDP）")
    ap.add_argument("--host", default="127.0.0.1", help="伺服器 IP")
    ap.add_argument("--server-port", type=int, default=5005)
    ap.add_argument("--listen-port", type=int, default=5006)
    ap.add_argument("--show-state", action="store_true", help="也印出 STATE")
    args = ap.parse_args()

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if hasattr(socket, "SIO_UDP_CONNRESET"):  # Windows：伺服器沒開時不要讓 recvfrom 出錯
        sock.ioctl(socket.SIO_UDP_CONNRESET, False)
    sock.bind(("0.0.0.0", args.listen_port))
    server = (args.host, args.server_port)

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
                if line.startswith("STATE") and not args.show_state:
                    continue
                print(f"  <- {line}")

    threading.Thread(target=recv_loop, daemon=True).start()
    print(f"[fake_unity] 伺服器 {args.host}:{args.server_port}，收 port {args.listen_port}")
    print("[fake_unity] h＝HELLO，其他文字直接送出，q 結束")
    send("HELLO")
    for text in sys.stdin:
        text = text.strip()
        if text == "q":
            break
        if text:
            send("HELLO" if text == "h" else text)
    sock.close()


if __name__ == "__main__":
    main()
