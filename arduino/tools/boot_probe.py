"""Mega 卡在開機程式（stk500v2 bootloader）的驗證實驗。

遊戲中 Mega 重開（按板子上的 RESET 鍵、電壓不穩）時 USB 不會斷，樹莓派照常送資料；
11/20 實測 Mega 會停在開機程式、韌體不跑。這支程式量兩件事：
  1. 一直送資料時，按 RESET 後會不會卡住（韌體沒回應）
  2. 停送之後要安靜多久，韌體才會自己跑起來（送出 HELLO）

做法：每 --interval 秒送一行 --line（預設 DUMP，韌體活著就會回一行 DUMP,...），
看到你按 RESET（回應停了）後再照樣送 --keep 秒，然後停送，量到收到 HELLO 花了幾秒。
序列埠全程開著（關掉序列埠會讓 Mega 重開，就量不準了）。

用法（先關掉 Serial Monitor 和伺服器；樹莓派上 sudo systemctl stop cross-defuse）：
    python arduino/tools/boot_probe.py COM15
    python arduino/tools/boot_probe.py COM15 --line HELLO --interval 2   # 模擬「每 2 秒送 HELLO 探測」
需要 pyserial：在 rpi-server 的 .venv 裡跑就有。
"""

from __future__ import annotations

import argparse
import sys
import threading
import time

try:
    import serial  # pyserial
except ImportError:  # pragma: no cover
    sys.exit("需要 pyserial：先啟用 rpi-server 的 .venv，或 pip install pyserial")

BAUD = 115200


class Reader(threading.Thread):
    """背景收資料：記下每一行（含時間），開機程式回的亂碼也記下來。"""

    def __init__(self, ser: "serial.Serial") -> None:
        super().__init__(daemon=True)
        self.ser = ser
        self.lock = threading.Lock()
        self.lines: list[tuple[float, str]] = []
        self.noise_bytes = 0
        self.stop = False

    def run(self) -> None:
        buf = b""
        while not self.stop:
            data = self.ser.read(self.ser.in_waiting or 1)
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                text = raw.decode("ascii", errors="replace").strip()
                # 開機程式回的位元組沒有換行，會黏在韌體的 HELLO 前面：找出這一行裡第一個認得的開頭
                starts = [i for i in (text.find(p) for p in ("ACK,", "HELLO", "DUMP", "ERR")) if i >= 0]
                with self.lock:
                    if starts:
                        i = min(starts)
                        self.noise_bytes += i
                        self.lines.append((time.monotonic(), text[i:]))
                    else:
                        self.noise_bytes += len(raw) + 1

    def since(self, t: float, prefix: str) -> list[float]:
        with self.lock:
            return [ts for ts, text in self.lines if ts >= t and text.startswith(prefix)]


def main() -> int:
    ap = argparse.ArgumentParser(description="Mega 卡在開機程式的驗證實驗")
    ap.add_argument("port")
    ap.add_argument("--line", default="DUMP", help="一直送的那一行（DUMP：韌體活著會回應；HELLO：模擬探測）")
    ap.add_argument("--interval", type=float, default=1.0, help="每幾秒送一次（樹莓派送 STATE 是 1 秒）")
    ap.add_argument("--keep", type=float, default=10.0, help="按 RESET 後照樣送幾秒")
    ap.add_argument("--wait", type=float, default=20.0, help="停送後最多等幾秒")
    args = ap.parse_args()
    reply = "DUMP" if args.line == "DUMP" else "ACK,HELLO"

    ser = serial.serial_for_url(args.port, BAUD, timeout=0.1)
    reader = Reader(ser)
    reader.start()
    print(f"開啟 {args.port}，Arduino 會自動重開機，等 HELLO…")
    t_open = time.monotonic()
    while not reader.since(t_open, "HELLO") and time.monotonic() - t_open < 5:
        time.sleep(0.05)
    if not reader.since(t_open, "HELLO"):
        print("✗ 5 秒內沒收到 HELLO，確認 COM 號碼、韌體有燒進去")
        return 1
    print(f"收到 HELLO。開始每 {args.interval:g} 秒送一次 {args.line}。")
    print(">>> 看到「韌體有回應」幾次之後，按一下 Mega 板子上的 RESET 鍵 <<<")

    last_send = [0.0]

    def send() -> float:
        ser.write((args.line + "\n").encode("ascii"))
        last_send[0] = time.monotonic()
        return last_send[0]

    # 階段 1：送到偵測到 RESET（回應停了）
    t_reset = None
    t_start = time.monotonic()
    while time.monotonic() - t_start < 120:
        t = send()
        time.sleep(args.interval)
        rebooted = reader.since(t_start, "HELLO")
        if rebooted:
            # 重開了，而且一直送的情況下韌體還是馬上跑起來
            print("  收到開機的 HELLO：按了 RESET，但沒有卡住")
            print(f"（開機程式回的其他位元組：{reader.noise_bytes}）")
            return 0
        if reader.since(t, reply):
            print("  韌體有回應")
        else:
            t_reset = t
            print("  沒有回應 → 看起來按了 RESET")
            break
    if t_reset is None:
        print("✗ 2 分鐘內沒偵測到 RESET")
        return 1

    # 階段 2：照樣送 --keep 秒，看會不會自己回來
    t_keep_end = t_reset + args.keep
    back_while_sending = None
    while time.monotonic() < t_keep_end:
        t = send()
        time.sleep(args.interval)
        hits = reader.since(t_reset, "HELLO")
        if hits:
            back_while_sending = hits[0] - t_reset
            break
    if back_while_sending is not None:
        print(f"一直送的情況下，{back_while_sending:.1f} 秒後收到 HELLO：沒有卡住")
    else:
        print(f"一直送 {args.keep:g} 秒都沒收到 HELLO：卡在開機程式")
        # 階段 3：停送，量多久回來
        t_quiet = time.monotonic()
        print(f"停送，最多等 {args.wait:g} 秒…")
        while time.monotonic() - t_quiet < args.wait and not reader.since(t_quiet, "HELLO"):
            time.sleep(0.05)
        hits = reader.since(t_quiet, "HELLO")
        if hits:
            print(f"距離最後一次送出 {hits[0] - last_send[0]:.1f} 秒後收到 HELLO：安靜下來就會自己恢復")
        else:
            print(f"停送 {args.wait:g} 秒還是沒收到 HELLO：要重新開埠（拉 DTR）才會恢復")
    print(f"（開機程式回的其他位元組：{reader.noise_bytes}）")
    reader.stop = True
    time.sleep(0.15)
    ser.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
