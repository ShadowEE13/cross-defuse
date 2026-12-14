"""⑥ 部署：systemd 服務檔的內容、SIGTERM 正常結束、UDP port 被佔用時的提示。"""

from __future__ import annotations

import configparser
import importlib.util
import os
import signal
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parent.parent
SERVICE = ROOT / "deploy" / "cross-defuse.service"
# server.py 一啟動就開序列埠（pyserial）；沒裝 pyserial 時子行程會在 import serial 失敗
HAS_PYSERIAL = importlib.util.find_spec("serial") is not None


def load_service() -> configparser.ConfigParser:
    cp = configparser.ConfigParser(interpolation=None, strict=True)
    cp.optionxform = str  # 保留大小寫（systemd 的 key 有分）
    cp.read(SERVICE, encoding="utf-8")
    return cp


def test_service_file_runs_server_from_venv_without_debug():
    svc = load_service()["Service"]
    assert svc["User"] == "rpi-class"
    assert svc["WorkingDirectory"] == "/home/rpi-class/cross-defuse/rpi-server"
    exec_start = svc["ExecStart"].split()
    assert exec_start == ["/home/rpi-class/cross-defuse/rpi-server/.venv/bin/python", "server.py"]
    assert "--debug" not in svc["ExecStart"]  # 正式開局由 Unity 送 START
    assert svc["Restart"] == "always"  # kill（SIGTERM）結束的也要重開
    assert "dialout" in svc["SupplementaryGroups"].split()


def test_service_file_starts_at_boot_and_gives_up_on_crash_loop():
    cp = load_service()
    assert cp["Install"]["WantedBy"] == "multi-user.target"
    assert int(cp["Unit"]["StartLimitBurst"]) > 0
    assert int(cp["Unit"]["StartLimitIntervalSec"]) > 0


def write_config(d: Path, listen_port: int) -> Path:
    cfg = d / "config.yaml"
    cfg.write_text(
        "network:\n"
        f"  listen_port: {listen_port}\n"
        "  pc_port: 5006\n"
        "serial:\n"
        "  arduino:\n"
        "    port: socket://127.0.0.1:9\n"  # 沒人聽的 port：只會警告、每秒重試
        "    probe_interval_sec: 0\n"
        "log:\n"
        f"  dir: {(d / 'logs').as_posix()}\n"
        "  level: INFO\n",
        encoding="utf-8",
    )
    return cfg


def start_server(cfg: Path) -> subprocess.Popen:
    env = dict(os.environ, PYTHONUNBUFFERED="1", PYTHONIOENCODING="utf-8")
    return subprocess.Popen(
        [sys.executable, "server.py", "--config", str(cfg)],
        cwd=ROOT, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
    )


def wait_for(proc: subprocess.Popen, text: str, timeout: float = 10.0) -> str:
    """讀 stdout 直到看到 text；回傳讀到的全部內容。"""
    seen = ""
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        line = proc.stdout.readline()
        if not line:
            if proc.poll() is not None:
                break
            continue
        seen += line.decode("utf-8", errors="replace")
        if text in seen:
            return seen
    raise AssertionError(f"沒等到 {text!r}，輸出：\n{seen}")


@pytest.mark.skipif(sys.platform == "win32", reason="Windows 沒有 SIGTERM（systemd 只在樹莓派上）")
@pytest.mark.skipif(not HAS_PYSERIAL, reason="沒裝 pyserial（pip install -r requirements-dev.txt）")
def test_sigterm_stops_server_cleanly():
    with tempfile.TemporaryDirectory() as tmp:
        proc = start_server(write_config(Path(tmp), 0))
        try:
            wait_for(proc, "伺服器啟動")
            proc.send_signal(signal.SIGTERM)
            out, _ = proc.communicate(timeout=5)
        finally:
            if proc.poll() is None:
                proc.kill()
                proc.wait()
        assert proc.returncode == 0
        assert "收到 SIGTERM" in out.decode("utf-8", errors="replace")


def test_port_in_use_says_stop_the_service():
    busy = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    busy.bind(("0.0.0.0", 0))
    port = busy.getsockname()[1]
    try:
        with tempfile.TemporaryDirectory() as tmp:
            proc = start_server(write_config(Path(tmp), port))
            try:
                out, _ = proc.communicate(timeout=10)
            finally:
                if proc.poll() is None:
                    proc.kill()
                    proc.wait()
    finally:
        busy.close()
    text = out.decode("utf-8", errors="replace")
    assert proc.returncode != 0
    assert f"開不了 UDP port {port}" in text
    assert "sudo systemctl stop cross-defuse" in text


def test_config_example_is_the_demo_setting():
    """助教照 README 複製範本就是 demo 設定：摩斯碼關（MODULES,13）、結尾開（A2）。"""
    import yaml

    from crossdefuse.game import GameConfig

    cfg = yaml.safe_load((ROOT / "config.example.yaml").read_text(encoding="utf-8"))
    g = GameConfig.from_config(cfg)
    assert (g.morse, g.finale, g.enabled_mask) == (False, True, 13)
