"""Arduino 壓力測試：照樹莓派補送整局資料的樣子，連續送一大串指令給 Arduino，
最後用 DUMP 看有沒有掉字（dropped）、loop() 一輪最久花多少時間（loopmax_us）。

Arduino 的硬體接收緩衝只有 64 bytes，loop() 一輪要在約 5 ms 內回來讀（arduino/README
「loop() 一輪的時間」）。這支程式送的比樹莓派還密（預設每行之間不留空檔），
同時讓階段在 EXPLORE／SYNC 之間切換、平台一直移動，逼 LCD、點矩陣、TM1637 一直重寫；
SYNC 時也送 LEVER（SG90 跟著轉），Arduino 每次進 SYNC 會回一行 POT（算在「其他回覆」裡）。

用法（先關掉 Arduino IDE 的 Serial Monitor；在樹莓派上要先 sudo systemctl stop cross-defuse 停掉伺服器）：
    python arduino/tools/serial_burst.py COM5             # Windows（裝置管理員查 COM 號碼）
    python arduino/tools/serial_burst.py /dev/ttyACM0     # 樹莓派（或 /dev/serial/by-id/...）
    python arduino/tools/serial_burst.py COM5 --seconds 30 --gap-ms 5

需要 pyserial：在 rpi-server 的 .venv 裡跑就有（pip install pyserial 也可以）。
開序列埠時 Arduino 會自動重開機，所以 loopmax_us 是從這次開機算起。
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
LOOPMAX_LIMIT_US = 5000

# 8×8 地圖（和 arduino/tests 的 MAP88 一樣）：E 出口、T 尖刺球、1 2 線索
MAP88 = (
    "MAP,8,8,"
    "...E...."
    ".T...T.."
    "..T....."
    "....1T.."
    ".T......"
    "...T..2."
    ".T...T.."
    "........"
)
CFG_LINES = [
    "MODULES,13",
    "CFG,SERIAL,4827",
    "CFG,BUTTON,HOLD,R,1",
    "CFG,SYNC,3,6",
    "CFG,WIRES,2",
]


def burst(k: int, seconds_left: int) -> list[str]:
    """第 k 次補送整局資料（像樹莓派收到 HELLO 時送的）。"""
    stage = "SYNC" if k % 2 else "EXPLORE"   # 每次都換階段：LCD 第 1 行整行重寫
    x, y = k % 8, 7 - (k // 8) % 8            # 平台一直移動：點矩陣要重畫
    lines = CFG_LINES + [
        MAP88,
        f"POS,{x},{y}",
        f"STAGE,{stage}",
        f"STATE,{seconds_left},0,0,{stage},{x},{y}",
    ]
    if stage == "SYNC":
        lines.append(f"LEVER,{(k * 37) % 101}")   # ④ SG90 每次轉到不同的位置
    return lines


class Reader(threading.Thread):
    """在背景收 Arduino 送回來的每一行。"""

    def __init__(self, ser: "serial.Serial") -> None:
        super().__init__(daemon=True)
        self.ser = ser
        self.lines: list[str] = []
        self.lock = threading.Lock()
        self.stop = False

    def run(self) -> None:
        buf = b""
        while not self.stop:
            try:
                data = self.ser.read(256)
            except serial.SerialException:
                return
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                raw, buf = buf.split(b"\n", 1)
                line = raw.decode("ascii", errors="replace").rstrip("\r")
                with self.lock:
                    self.lines.append(line)

    def snapshot(self) -> list[str]:
        with self.lock:
            return list(self.lines)

    def wait_for(self, prefix: str, timeout: float) -> str | None:
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            for line in reversed(self.snapshot()):
                if line.startswith(prefix):
                    return line
            time.sleep(0.05)
        return None


def send(ser: "serial.Serial", lines: list[str], gap_ms: float) -> int:
    """送出好幾行；gap_ms=0 就整串一次寫出去（字元之間完全沒有空檔）。回傳送了幾個位元組。"""
    if gap_ms <= 0:
        data = "".join(line + "\n" for line in lines).encode("ascii")
        ser.write(data)
        return len(data)
    total = 0
    for line in lines:
        data = (line + "\n").encode("ascii")
        ser.write(data)
        total += len(data)
        time.sleep(gap_ms / 1000)
    return total


def parse_dump(line: str) -> dict[str, str]:
    fields = {}
    for part in line.split(",")[1:]:
        if "=" in part:
            key, value = part.split("=", 1)
            fields[key] = value
    return fields


def main() -> int:
    ap = argparse.ArgumentParser(description="Arduino 壓力測試：連續補送整局資料，最後看 DUMP 的 dropped 和 loopmax_us")
    ap.add_argument("port", help="序列埠，例如 COM5、/dev/ttyACM0、/dev/serial/by-id/...")
    ap.add_argument("--seconds", type=float, default=10, help="要送多久（預設 10 秒）")
    ap.add_argument("--interval-ms", type=float, default=200, help="多久補送一次整局資料（預設 200 ms）")
    ap.add_argument("--gap-ms", type=float, default=0,
                    help="每行之間隔幾 ms（預設 0＝完全不留空檔，比樹莓派的 5 ms 還密）")
    args = ap.parse_args()

    print(f"開啟 {args.port}（{BAUD} baud），Arduino 會自動重開機…")
    try:
        ser = serial.serial_for_url(args.port, BAUD, timeout=0.1)
    except serial.SerialException as e:
        print(f"開不了序列埠：{e}\n（Serial Monitor 或樹莓派伺服器是不是還開著？）")
        return 2
    reader = Reader(ser)
    reader.start()

    if reader.wait_for("HELLO", 5.0) is None:
        print("5 秒內沒收到 HELLO（板子可能沒有重開機），繼續測")
    else:
        print("收到 HELLO")
    time.sleep(0.3)

    seconds_left = 300
    send(ser, ["STATE,300,0,0,IDLE,0,0"], args.gap_ms)
    time.sleep(0.5)
    sent = send(ser, CFG_LINES + [MAP88, "POS,3,7", "GAME_START,300"], args.gap_ms)

    start = time.monotonic()
    next_at = start
    k = 0
    while time.monotonic() - start < args.seconds:
        now = time.monotonic()
        if now < next_at:
            time.sleep(min(0.01, next_at - now))
            continue
        seconds_left = max(1, 300 - int(now - start))
        sent += send(ser, burst(k, seconds_left), args.gap_ms)
        k += 1
        next_at += args.interval_ms / 1000
    time.sleep(0.5)  # 讓最後一串收完、畫面寫完

    send(ser, ["DUMP"], 0)
    dump = reader.wait_for("DUMP,", 2.0)
    reader.stop = True
    time.sleep(0.15)
    ser.close()

    lines = reader.snapshot()
    errs = [line for line in lines if line.startswith("ERR")]
    others = [line for line in lines if not line.startswith(("HELLO", "DUMP", "ERR")) and line]

    print(f"\n送了 {k} 次整局資料、共 {sent} bytes（每行間隔 {args.gap_ms:g} ms）")
    ok = True
    if dump is None:
        print("✗ 沒收到 DUMP 的回覆")
        return 1
    print(dump)
    fields = parse_dump(dump)
    dropped = int(fields.get("dropped", "-1"))
    loopmax = int(fields.get("loopmax_us", "-1"))
    if dropped != 0:
        ok = False
        print(f"✗ dropped={dropped}：有整行被丟掉（太長，或字元被吃掉後兩行黏在一起）")
    if errs:
        ok = False
        print(f"✗ Arduino 回了 {len(errs)} 行 ERR（代表收到的行壞掉了），前幾行：")
        for line in errs[:5]:
            print("   ", line)
    if loopmax < 0 or loopmax > LOOPMAX_LIMIT_US:
        ok = False
        print(f"✗ loopmax_us={loopmax}，超過 {LOOPMAX_LIMIT_US}")
    if others:
        print(f"（其他回覆 {len(others)} 行，例如 {others[0]!r}）")
    if ok:
        print(f"✓ 沒有掉字、沒有 ERR，loopmax_us={loopmax}（< {LOOPMAX_LIMIT_US}）")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
