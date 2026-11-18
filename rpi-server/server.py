"""Cross Defuse 樹莓派遊戲伺服器：進入點。

用法（在 rpi-server/ 底下）：
    python server.py                                   # 讀 config.yaml
    python server.py --arduino socket://127.0.0.1:7000 # 接 tools/fake_arduino.py
    python server.py --log-level DEBUG                 # 連 STATE、POT、LEVER 都印出來

指令格式見 protocol/PROTOCOL.md；架構說明見 rpi-server/README.md。
"""

from __future__ import annotations

import argparse
import logging
import queue
import sys
import time
from datetime import datetime
from pathlib import Path

import yaml

from crossdefuse import __version__
from crossdefuse.game import ARDUINO, MAX78000, PC, Game, Outbound
from crossdefuse.links import LinkStatus, Received, SerialLink, UdpLink
from crossdefuse.protocol import ProtocolError, parse_line

HERE = Path(__file__).resolve().parent
TICK_SEC = 0.02  # 主迴圈週期：20 ms

log = logging.getLogger("server")


def load_config(path_arg: str | None) -> tuple[dict, Path]:
    if path_arg:
        path = Path(path_arg)
    else:
        path = HERE / "config.yaml"
        if not path.exists():
            path = HERE / "config.example.yaml"
            print("找不到 config.yaml，先用 config.example.yaml（正式使用請複製一份再改）",
                  file=sys.stderr)
    with open(path, encoding="utf-8") as f:
        return yaml.safe_load(f) or {}, path


def setup_logging(level: str, log_dir: Path) -> Path:
    log_dir.mkdir(parents=True, exist_ok=True)
    log_file = log_dir / f"server-{datetime.now():%Y%m%d-%H%M%S}.log"
    fmt = logging.Formatter("%(asctime)s.%(msecs)03d %(levelname)-7s %(name)-6s %(message)s",
                            "%H:%M:%S")
    # Windows 舊版終端機印不出某些字時用 ? 代替，不要讓程式當掉
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(errors="replace")
    console = logging.StreamHandler(sys.stdout)
    console.setFormatter(fmt)
    console.setLevel(level)
    file = logging.FileHandler(log_file, encoding="utf-8")
    file.setFormatter(fmt)
    file.setLevel(logging.DEBUG)  # 檔案一律完整記錄，debug 時用得到
    root = logging.getLogger()
    root.setLevel(logging.DEBUG)
    root.addHandler(console)
    root.addHandler(file)
    return log_file


def err_line(raw: str) -> str:
    """回覆 ERR,<原始內容>；原始內容的空白換成 _、太長截斷，避免對方再解析失敗。"""
    cleaned = "".join("_" if ch.isspace() else ch for ch in raw.strip("\r\n"))[:64]
    return f"ERR,{cleaned or '_'}\n"


class Server:
    def __init__(self, cfg: dict, arduino_url: str | None) -> None:
        self.events: queue.Queue = queue.Queue()
        self.game = Game(cfg.get("game", {}))

        net = cfg.get("network", {})
        self.udp = UdpLink(PC, int(net.get("listen_port", 5005)), int(net.get("pc_port", 5006)),
                           self.events)

        self.serials: dict[str, SerialLink] = {}
        ser_cfg = cfg.get("serial", {})
        ard = ser_cfg.get("arduino", {})
        url = arduino_url or str(ard.get("port", ""))
        if not url or "TODO" in url:
            raise SystemExit("config.yaml 的 serial.arduino.port 還沒填（或用 --arduino 指定）")
        self.serials[ARDUINO] = SerialLink(
            ARDUINO, url, int(ard.get("baudrate", 115200)), self.events,
            boot_wait=float(ard.get("boot_wait_sec", 2.0)),
        )
        mx = ser_cfg.get("max78000", {})
        if mx.get("enabled", False):
            # 選做：MAX78000 還沒定要不要握手（PROTOCOL 待決定），先不握手
            self.serials[MAX78000] = SerialLink(
                MAX78000, str(mx["port"]), int(mx.get("baudrate", 115200)), self.events,
                handshake=False,
            )

    def run(self) -> None:
        self.udp.start()
        for link in self.serials.values():
            link.start()
        log.info("伺服器啟動，按 Ctrl+C 結束")
        try:
            while True:
                try:
                    ev = self.events.get(timeout=TICK_SEC)
                except queue.Empty:
                    ev = None
                now = time.monotonic()
                out: list[Outbound] = []
                while ev is not None:  # 一次把 queue 裡的事件處理完
                    out += self.process(ev, now)
                    try:
                        ev = self.events.get_nowait()
                    except queue.Empty:
                        ev = None
                out += self.game.tick(now)
                self.dispatch(out)
        except KeyboardInterrupt:
            log.info("收到 Ctrl+C，結束")
        finally:
            self.udp.close()
            for link in self.serials.values():
                link.close()

    def process(self, ev: object, now: float) -> list[Outbound]:
        if isinstance(ev, LinkStatus):
            return self.game.on_link(ev.source, ev.ready, now)
        if not isinstance(ev, Received):
            return []

        # MAX78000 的範例程式會印很多 log，只處理 KW, 開頭的行（PROTOCOL 第 2 節）
        if ev.source == MAX78000 and not ev.line.startswith("KW,"):
            return []

        try:
            msg = parse_line(ev.line)
        except ProtocolError as exc:
            log.warning("%s 送來無法解析的行（%s）：%r", ev.source, exc, ev.line)
            if ev.source == PC and ev.addr is not None:
                self.udp.reply(ev.addr, err_line(ev.line))
            elif ev.source in self.serials:
                self.serials[ev.source].send(err_line(ev.line))
            return []
        if msg is None:
            return []

        if ev.source == PC and msg.cmd == "HELLO" and ev.addr is not None:
            self.udp.set_peer(ev.addr[0])
        return self.game.handle(ev.source, msg, now)

    def dispatch(self, out: list[Outbound]) -> None:
        for o in out:
            if o.dest == PC:
                if not self.udp.send(o.line):
                    log.debug("還不知道 PC 位址，丟掉：%s", o.line.strip())
            elif o.dest in self.serials:
                if not self.serials[o.dest].send(o.line):
                    log.debug("%s 沒連上，丟掉：%s", o.dest, o.line.strip())
            else:
                log.warning("未知的目的地 %s：%s", o.dest, o.line.strip())


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Cross Defuse 樹莓派遊戲伺服器")
    ap.add_argument("--config", help="設定檔路徑（預設 config.yaml，沒有就用 config.example.yaml）")
    ap.add_argument("--arduino", help="覆蓋 serial.arduino.port，例如 COM5 或 socket://127.0.0.1:7000")
    ap.add_argument("--log-level", default=None, help="終端機顯示的等級：DEBUG／INFO／WARNING")
    args = ap.parse_args(argv)

    cfg, cfg_path = load_config(args.config)
    log_cfg = cfg.get("log", {})
    level = (args.log_level or log_cfg.get("level", "INFO")).upper()
    log_file = setup_logging(level, HERE / log_cfg.get("dir", "logs"))
    log.info("Cross Defuse server v%s｜設定檔 %s｜log 檔 %s",
             __version__, cfg_path.name, log_file)

    Server(cfg, args.arduino).run()


if __name__ == "__main__":
    main()
