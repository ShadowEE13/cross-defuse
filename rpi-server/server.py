"""Cross Defuse 樹莓派遊戲伺服器：進入點。

用法（在 rpi-server/ 底下）：
    python server.py                                   # 讀 config.yaml
    python server.py --arduino socket://127.0.0.1:7000 # 接 tools/fake_arduino.py
    python server.py --log-level DEBUG                 # 連 STATE、POT、LEVER 都印出來
    python server.py --debug                           # 另外接受 DEBUG,START／DEBUG,RESET（測試用）
    python server.py --seed 42                         # 固定地圖（同一個種子、同樣的開局順序＝同樣的地圖）

正式開局、重開由 Unity 送 START,<seq>／RESET,<seq>（PROTOCOL 4.8），不用加 --debug。
樹莓派上平常由 systemd 的 cross-defuse 服務在背景執行（deploy/cross-defuse.service）；
要手動跑之前先 sudo systemctl stop cross-defuse，不然 UDP port 會被佔用。

指令格式見 protocol/PROTOCOL.md；架構說明見 rpi-server/README.md。
"""

from __future__ import annotations

import argparse
import logging
import queue
import signal
import sys
import threading
import time
from datetime import datetime
from pathlib import Path

import yaml

from crossdefuse import __version__
from crossdefuse.game import ARDUINO, MAX78000, PC, Game, GameConfig, Outbound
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


def _err_char(ch: str) -> str:
    if ch.isspace():
        return "_"
    if "!" <= ch <= "~":  # 可列印的 ASCII（33–126）照原樣
        return ch
    return "?"  # 中文、亂碼位元組（解碼後是 U+FFFD）、控制字元


def err_line(raw: str) -> str:
    """回覆 ERR,<原始內容>。

    原始內容只保留可列印的 ASCII：空白換成 _，其他（中文、亂碼、控制字元）換成 ?，
    太長截到 64 字元。這樣回覆一定送得出去，對方也不會再解析失敗。
    """
    cleaned = "".join(_err_char(ch) for ch in raw.strip("\r\n"))[:64]
    return f"ERR,{cleaned or '_'}\n"


def probe_settings(ard: dict) -> tuple[float, float]:
    """serial.arduino.probe_interval_sec／probe_timeout_sec（PROTOCOL v0.5 4.1）。
    沒寫用 2.0／5.0；probe_interval_sec 寫 0 就不探測。逾時要大於間隔的 2 倍，
    漏掉一次回覆才不會誤判，不是的話啟動時警告（照設定執行）。"""
    interval = float(ard.get("probe_interval_sec", 2.0))
    timeout = float(ard.get("probe_timeout_sec", 5.0))
    if interval <= 0:
        log.warning("serial.arduino.probe_interval_sec 是 %s：不探測 Arduino 卡住（PROTOCOL 4.1）", interval)
        return 0.0, 0.0
    if timeout <= 2 * interval:
        log.warning("serial.arduino.probe_timeout_sec（%s）應該大於 probe_interval_sec（%s）的 2 倍，"
                    "不然漏掉一次 ACK,HELLO 就會誤判 Arduino 卡住、重新開埠", timeout, interval)
    return interval, timeout


class Server:
    def __init__(self, cfg: dict, arduino_url: str | None, debug: bool = False,
                 seed: int | None = None) -> None:
        self.events: queue.Queue = queue.Queue()
        self._stop = threading.Event()
        self._stop_reason = ""
        self.game = Game(GameConfig.from_config(cfg, debug=debug, seed=seed))

        net = cfg.get("network", {})
        self.udp = UdpLink(PC, int(net.get("listen_port", 5005)), int(net.get("pc_port", 5006)),
                           self.events)

        self.serials: dict[str, SerialLink] = {}
        ser_cfg = cfg.get("serial", {})
        ard = ser_cfg.get("arduino", {})
        url = arduino_url or str(ard.get("port", ""))
        if not url or "TODO" in url:
            raise SystemExit("config.yaml 的 serial.arduino.port 還沒填（或用 --arduino 指定）")
        probe_interval, probe_timeout = probe_settings(ard)
        self.serials[ARDUINO] = SerialLink(
            ARDUINO, url, int(ard.get("baudrate", 115200)), self.events,
            boot_wait=float(ard.get("boot_wait_sec", 2.0)),
            line_gap=float(ard.get("line_gap_ms", 5)) / 1000.0,
            probe_interval=probe_interval, probe_timeout=probe_timeout,
        )
        mx = ser_cfg.get("max78000", {})
        if mx.get("enabled", False):
            # MAX78000 語音控制平台 12/8 砍掉、未實作（範本 enabled: false）；保留接上去的位置，不握手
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
            while not self._stop.is_set():
                try:
                    ev = self.events.get(timeout=TICK_SEC)
                except queue.Empty:
                    ev = None
                now = time.monotonic()
                out: list[Outbound] = []
                while ev is not None:  # 一次把 queue 裡的事件處理完
                    out += self._guard("事件", self.process, ev, now)
                    try:
                        ev = self.events.get_nowait()
                    except queue.Empty:
                        ev = None
                out += self._guard("tick", self.game.tick, now)
                self.dispatch(out)
        except KeyboardInterrupt:
            log.info("收到 Ctrl+C，結束")
        else:
            if self._stop_reason:
                log.info("%s，結束", self._stop_reason)
        finally:
            self.udp.close()
            for link in self.serials.values():
                link.close()

    def stop(self, reason: str = "") -> None:
        """讓 run() 結束：手動跑時按 Ctrl+C；systemd（systemctl stop、kill）送 SIGTERM 時由 main() 呼叫。"""
        self._stop_reason = reason
        self._stop.set()

    @staticmethod
    def _guard(what: str, fn, *args) -> list[Outbound]:
        """執行一次處理；有任何沒想到的例外就記 log、略過這一筆，伺服器繼續跑。

        demo 時伺服器當掉＝整局重來，所以單一事件出錯不能讓整支程式結束。
        """
        try:
            return fn(*args)
        except Exception:  # noqa: BLE001
            log.exception("處理%s時發生錯誤，略過這一筆，伺服器繼續執行：%r", what, args[:1])
            return []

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
            if msg is None:
                return []
            if ev.source == PC and msg.cmd == "HELLO" and ev.addr is not None:
                self.udp.set_peer(ev.addr[0])
            # game.py 發現參數不對（例如 seq 不是整數、不認得的模組）也丟 ProtocolError
            return self.game.handle(ev.source, msg, now)
        except ProtocolError as exc:
            log.warning("%s 送來無法解析的行（%s）：%r", ev.source, exc, ev.line)
            self._reply_err(ev)
            return []

    def _reply_err(self, ev: Received) -> None:
        """回覆 ERR,<原始內容> 給送來的那一端（PROTOCOL 第 2 節）。"""
        if ev.source == PC and ev.addr is not None:
            self.udp.reply(ev.addr, err_line(ev.line))
        elif ev.source in self.serials:
            self.serials[ev.source].send(err_line(ev.line))

    def dispatch(self, out: list[Outbound]) -> None:
        for o in out:
            self._guard("送出", self._send_one, o)

    def _send_one(self, o: Outbound) -> list[Outbound]:
        if o.dest == PC:
            if not self.udp.send(o.line):
                log.debug("還不知道 PC 位址，丟掉：%s", o.line.strip())
        elif o.dest in self.serials:
            if not self.serials[o.dest].send(o.line):
                log.debug("%s 沒連上，丟掉：%s", o.dest, o.line.strip())
        else:
            log.warning("未知的目的地 %s：%s", o.dest, o.line.strip())
        return []


def main(argv: list[str] | None = None) -> None:
    ap = argparse.ArgumentParser(description="Cross Defuse 樹莓派遊戲伺服器")
    ap.add_argument("--config", help="設定檔路徑（預設 config.yaml，沒有就用 config.example.yaml）")
    ap.add_argument("--arduino", help="覆蓋 serial.arduino.port，例如 COM5 或 socket://127.0.0.1:7000")
    ap.add_argument("--log-level", default=None, help="終端機顯示的等級：DEBUG／INFO／WARNING")
    ap.add_argument("--debug", action="store_true",
                    help="另外接受除錯指令 DEBUG,START（開局）、DEBUG,RESET（回 IDLE），給假 Arduino、"
                         "fake_unity --remote 用；不在協定裡，正式 demo 不要加（Unity 送 START／RESET 不需要）")
    ap.add_argument("--seed", type=int, default=None,
                    help="地圖的亂數種子：同一個種子、同樣的開局順序就是同樣的地圖（測試、重現問題用）")
    args = ap.parse_args(argv)

    cfg, cfg_path = load_config(args.config)
    log_cfg = cfg.get("log", {})
    level = (args.log_level or log_cfg.get("level", "INFO")).upper()
    log_file = setup_logging(level, HERE / log_cfg.get("dir", "logs"))
    log.info("Cross Defuse server v%s｜設定檔 %s｜log 檔 %s",
             __version__, cfg_path.name, log_file)

    if args.debug:
        log.warning("除錯模式：另外接受 DEBUG,START 開局、DEBUG,RESET 回 IDLE（任何一端送都可以）")
    if args.seed is not None:
        log.info("地圖種子 %d（同樣的開局順序會出同樣的地圖）", args.seed)
    try:
        server = Server(cfg, args.arduino, debug=args.debug, seed=args.seed)
    except ValueError as exc:  # 例如 features.platform_input 填錯
        raise SystemExit(f"設定檔有誤：{exc}") from exc
    except OSError as exc:  # UDP port 被佔用：通常是背景的 systemd 服務還在跑
        port = cfg.get("network", {}).get("listen_port", 5005)
        log.error("開不了 UDP port %s：%s", port, exc)
        raise SystemExit(f"開不了 UDP port {port}（{exc}）。另一支伺服器還在跑？"
                         "樹莓派上先 sudo systemctl stop cross-defuse 再手動執行") from exc

    # systemctl stop、kill 送的是 SIGTERM：停主迴圈、關連線，正常結束（log 會記一行）
    signal.signal(signal.SIGTERM, lambda signum, frame: server.stop("收到 SIGTERM（systemctl stop 或 kill）"))
    server.run()


if __name__ == "__main__":
    main()
