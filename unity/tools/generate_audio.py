"""產生 VR 端的音效（Cross Defuse，Unity 美術包 ②、密室版）。

用法（在 repo 根目錄）：
    python unity/tools/generate_audio.py

輸出到 unity/CrossDefuseVR/Assets/_Project/Resources/Audio/，執行時用 Resources.Load 讀取。
全部用 numpy、scipy 合成，44.1 kHz、16 位元、單聲道；亂數種子固定，每次產生的檔案都一樣。
檔名後面有 _loop 的是循環音，頭尾接得起來（雜訊用 FFT 濾波，本身就是週期性的）。
"""

from pathlib import Path

import numpy as np
from scipy import signal
from scipy.io import wavfile

RATE = 44100
OUT = Path(__file__).resolve().parent.parent / "CrossDefuseVR" / "Assets" / "_Project" / "Resources" / "Audio"
RNG = np.random.default_rng(20261210)


def t_axis(seconds: float) -> np.ndarray:
    return np.arange(int(seconds * RATE)) / RATE


def save(name: str, wave: np.ndarray, peak_db: float = -1.0) -> None:
    """正規化到 peak_db（dBFS），頭尾各 3 ms 淡入淡出（循環音不淡），存成 16 位元 WAV。"""
    wave = np.asarray(wave, dtype=np.float64)
    if not name.endswith("_loop.wav"):
        fade = int(0.003 * RATE)
        ramp = np.linspace(0.0, 1.0, fade)
        wave[:fade] *= ramp
        wave[-fade:] *= ramp[::-1]
    wave = wave / (np.max(np.abs(wave)) + 1e-9) * 10 ** (peak_db / 20)
    OUT.mkdir(parents=True, exist_ok=True)
    wavfile.write(OUT / name, RATE, (wave * 32767).astype(np.int16))
    print(f"{name}: {len(wave) / RATE:.2f} s")


def env(t: np.ndarray, attack: float, decay: float) -> np.ndarray:
    """attack 秒線性上升，之後以 decay 秒為時間常數指數衰減。"""
    rise = np.clip(t / max(attack, 1e-4), 0.0, 1.0)
    return rise * np.exp(-np.maximum(t - attack, 0.0) / decay)


def noise(n: int) -> np.ndarray:
    return RNG.normal(0.0, 1.0, n)


def band(x: np.ndarray, low: float | None, high: float | None, order: int = 4) -> np.ndarray:
    """巴特沃斯濾波；low、high 是 Hz，None 表示那一邊不濾。"""
    if low and high:
        sos = signal.butter(order, [low, high], "bandpass", fs=RATE, output="sos")
    elif low:
        sos = signal.butter(order, low, "highpass", fs=RATE, output="sos")
    else:
        sos = signal.butter(order, high, "lowpass", fs=RATE, output="sos")
    return signal.sosfilt(sos, x)


def periodic_noise(n: int, low: float, high: float) -> np.ndarray:
    """用 FFT 在頻域裡留下 low～high 的雜訊，結果本身是週期性的，可以無縫循環。"""
    spectrum = np.fft.rfft(noise(n))
    freqs = np.fft.rfftfreq(n, 1 / RATE)
    mask = (freqs >= low) & (freqs <= high)
    return np.fft.irfft(spectrum * mask, n)


def loop_freq(freq: float, seconds: float) -> float:
    """把頻率調到在循環長度內剛好整數個週期，循環接縫才不會有喀聲。"""
    return round(freq * seconds) / seconds


def bell(t: np.ndarray, freq: float, decay: float) -> np.ndarray:
    """鐘聲：基頻加幾個不和諧的泛音，各自衰減。"""
    partials = [(1.0, 1.0), (2.0, 0.45), (2.76, 0.25), (5.4, 0.12)]
    return sum(a * np.sin(2 * np.pi * freq * k * t) * np.exp(-t * k / decay) for k, a in partials)


def place(total: float, *events) -> np.ndarray:
    """把 (起始秒, 波形) 疊到一條長 total 秒的音軌上。"""
    out = np.zeros(int(total * RATE))
    for start, wave in events:
        i = int(start * RATE)
        j = min(len(out), i + len(wave))
        out[i:j] += wave[: j - i]
    return out


# ---------- 美術包 ② ----------

def strike() -> None:
    """失誤：低沉撞擊＋刺耳的短嗡聲。"""
    t = t_axis(0.5)
    thud_freq = 90 * np.exp(-t * 6) + 45
    thud = np.sin(2 * np.pi * np.cumsum(thud_freq) / RATE) * env(t, 0.002, 0.12)
    buzz = signal.sawtooth(2 * np.pi * 150 * t) + 0.6 * signal.sawtooth(2 * np.pi * 157 * t)
    buzz = np.tanh(3 * band(buzz, None, 2500)) * env(t, 0.005, 0.15) * 0.5
    hit = band(noise(len(t)), 200, 3000) * env(t, 0.0005, 0.02) * 0.6
    save("strike.wav", thud + buzz + hit)


def module_solved() -> None:
    """模組解開：上升的三和弦（C5 E5 G5 C6）。"""
    notes = [523.25, 659.25, 783.99, 1046.5]
    t = t_axis(0.9)
    events = [(i * 0.09, bell(t, f, 0.35) * (0.8 + 0.1 * i)) for i, f in enumerate(notes)]
    save("module_solved.wav", place(1.3, *events))


def door_open() -> None:
    """同步門打開：金屬門閂兩聲＋放氣聲。"""
    t = t_axis(0.25)
    clank = band(noise(len(t)), 800, 6000) * env(t, 0.0005, 0.03)
    clank += sum(np.sin(2 * np.pi * f * t) * env(t, 0.001, 0.08) * 0.4 for f in (310, 740, 1180))
    t2 = t_axis(1.1)
    hiss = band(noise(len(t2)), 2500, 9000) * env(t2, 0.05, 0.35) * 0.35
    save("door_open.wav", place(1.4, (0.0, clank), (0.12, clank * 0.7), (0.2, hiss)))


def lever_clunk() -> None:
    """出口拉桿拉到底：沉重的金屬卡榫聲。"""
    t = t_axis(0.6)
    body = sum(a * np.sin(2 * np.pi * f * t) * env(t, 0.001, d) for f, a, d in ((95, 1.0, 0.12), (210, 0.5, 0.08), (530, 0.3, 0.05)))
    click = band(noise(len(t)), 1500, 8000) * env(t, 0.0003, 0.01) * 0.8
    save("lever_clunk.wav", body + click)


def explosion() -> None:
    """爆炸：寬頻爆裂＋低頻轟聲＋長的隆隆餘響。"""
    t = t_axis(3.2)
    burst = noise(len(t)) * env(t, 0.001, 0.08)
    boom_freq = 70 * np.exp(-t * 3) + 32
    boom = np.sin(2 * np.pi * np.cumsum(boom_freq) / RATE) * env(t, 0.003, 0.6) * 1.2
    rumble = band(noise(len(t)), None, 220) * env(t, 0.02, 1.1) * 3.0
    crackle = band(noise(len(t)) * (RNG.random(len(t)) < 0.004), 1500, 7000) * env(t, 0.05, 0.5) * 6
    save("explosion.wav", np.tanh(1.6 * (burst * 0.8 + boom + rumble + crackle)))


def defused() -> None:
    """拆彈成功：明亮的上行琶音（G4 B4 D5 G5 B5）＋最後的和弦。"""
    notes = [392.0, 493.88, 587.33, 783.99, 987.77]
    t = t_axis(1.4)
    events = [(i * 0.1, bell(t, f, 0.5)) for i, f in enumerate(notes)]
    chord = sum(np.sin(2 * np.pi * f * t) for f in (783.99, 987.77, 1174.66)) * env(t, 0.02, 0.7) * 0.5
    save("defused.wav", place(2.0, *events, (0.5, chord)))


def round_start() -> None:
    """開局：往上滑的啟動聲。"""
    t = t_axis(0.8)
    freq = 180 + 520 * (t / t[-1]) ** 1.5
    phase = 2 * np.pi * np.cumsum(freq) / RATE
    tone = (np.sin(phase) + 0.3 * np.sin(2 * phase) + 0.15 * np.sin(3 * phase)) * env(t, 0.05, 0.45)
    save("round_start.wav", tone + bell(t, 1400, 0.15) * 0.15)


def arrive() -> None:
    """平台抵達出口（進入同步鎖）：低的兩音提示。"""
    t = t_axis(0.7)
    save("arrive.wav", place(0.9, (0.0, bell(t, 392.0, 0.3)), (0.16, bell(t, 523.25, 0.4))))


def ui_click() -> None:
    """頭盔面板按鈕：短促的點擊。"""
    t = t_axis(0.06)
    save("ui_click.wav", np.sin(2 * np.pi * 1800 * t) * env(t, 0.0005, 0.012) + band(noise(len(t)), 3000, 9000) * env(t, 0.0003, 0.004) * 0.4, -6.0)


def heartbeat() -> None:
    """最後 30 秒的心跳：咚、咚兩下低頻。"""
    t = t_axis(0.25)
    beat = np.sin(2 * np.pi * (55 + 25 * np.exp(-t * 30)) * t) * env(t, 0.004, 0.06)
    save("heartbeat.wav", place(0.7, (0.0, beat), (0.2, beat * 0.7)))


def platform_move_loop() -> None:
    """平台移動：機械嗡聲（循環 1 秒）。"""
    seconds = 1.0
    t = t_axis(seconds)
    hum = sum(a * np.sin(2 * np.pi * loop_freq(f, seconds) * t) for f, a in ((60, 1.0), (120, 0.5), (183, 0.25)))
    wobble = 1 + 0.15 * np.sin(2 * np.pi * loop_freq(4, seconds) * t)
    grind = periodic_noise(len(t), 300, 1800) * 2.0
    save("platform_move_loop.wav", hum * wobble * 0.6 + grind * 0.5, -3.0)


def ambient_drone_loop() -> None:
    """環境低頻嗡聲（循環 8 秒）：兩個低音慢慢拍動＋很淡的風聲。"""
    seconds = 8.0
    t = t_axis(seconds)
    tones = sum(a * np.sin(2 * np.pi * loop_freq(f, seconds) * t) for f, a in ((55, 1.0), (55.25, 0.8), (82.5, 0.45), (110.125, 0.2)))
    swell = 1 + 0.25 * np.sin(2 * np.pi * loop_freq(0.25, seconds) * t)
    wind = periodic_noise(len(t), 150, 900) * 3.0
    save("ambient_drone_loop.wav", tones * swell + wind * 0.3, -3.0)


# ---------- 密室版（feature/vr-escape-room） ----------

def cage_unlock() -> None:
    """房間 2 的籠子打開：兩聲金屬解鎖、往上升的馬達聲、最後一聲提示音。"""
    t = t_axis(0.2)
    latch = band(noise(len(t)), 1200, 7000) * env(t, 0.0005, 0.02)
    latch += sum(np.sin(2 * np.pi * f * t) * env(t, 0.001, 0.06) * 0.5 for f in (420, 960, 1530))
    t2 = t_axis(0.8)
    freq = 140 + 160 * t2 / t2[-1]
    motor = signal.sawtooth(2 * np.pi * np.cumsum(freq) / RATE) * env(t2, 0.05, 0.5) * 0.25
    motor = band(motor, None, 1800)
    t3 = t_axis(0.6)
    ding = bell(t3, 880.0, 0.25) * 0.6
    save("cage_unlock.wav", place(1.5, (0.0, latch), (0.1, latch * 0.8), (0.18, motor), (0.85, ding)))


if __name__ == "__main__":
    strike()
    module_solved()
    door_open()
    lever_clunk()
    explosion()
    defused()
    round_start()
    arrive()
    ui_click()
    heartbeat()
    platform_move_loop()
    ambient_drone_loop()
    cage_unlock()
