# rpi-server/：樹莓派遊戲伺服器

遊戲的唯一狀態來源：倒數、失誤、每局隨機地圖、平台位置、模組是否解除，都由這裡決定；同時轉發 PC（Unity）與 Arduino（以及選做的 MAX78000）之間的訊息。指令格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md)。

樹莓派不接任何 GPIO 元件（點矩陣接在 Arduino Mega 上），只跑 Python，所以**整支伺服器可以在 PC（Windows）上執行和測試**，最後再搬到樹莓派。

## 環境

| 項目 | 版本 |
|---|---|
| Raspberry Pi 型號 | TODO |
| OS | TODO（預計 Raspberry Pi OS Bookworm 64-bit Lite） |
| Python | 3.10 以上（Bookworm 內建 3.11） |
| 套件 | `requirements.txt`：pyserial、PyYAML；測試另外用 `requirements-dev.txt`：pytest |

## 在 PC（Windows）上執行

不需要任何硬體：用 `tools/fake_arduino.py` 假裝 Arduino、`tools/fake_unity.py` 假裝 Unity。VR 端開發時，可以把假 Unity 換成真的 Unity。

第一次先建虛擬環境（在 `rpi-server/` 底下，Git Bash）：

```bash
cd rpi-server
py -m venv .venv                   # 沒有 py（例如裝的是 Anaconda）就改用：python -m venv .venv
source .venv/Scripts/activate      # PowerShell：.venv\Scripts\Activate.ps1；Anaconda Prompt／cmd：.venv\Scripts\activate
pip install -r requirements-dev.txt
```

- 輸入 `python --version` 確認是 3.10 以上。
- 啟用 `.venv` 之後，`python`、`pip` 用的都是 `.venv` 裡的（Anaconda 也一樣），套件不會裝進 conda 環境。

之後每次開三個終端機（都要先 `cd rpi-server` 並啟用 `.venv`）：

```bash
python tools/fake_arduino.py       # 終端機 1：假 Arduino（等伺服器連進來）
python server.py --debug           # 終端機 2：伺服器（--debug 才能用 start 開局，見下方「開局」）
python tools/fake_unity.py         # 終端機 3：假 Unity（要測 Unity 時改成在 Unity 按 Play）
```

- 沒有 `config.yaml` 時，`server.py` 會直接用 `config.example.yaml`，裡面的 Arduino 預設就是 `socket://127.0.0.1:7000`（假 Arduino）。
- 要接 USB 上的真 Arduino：`python server.py --arduino COM5`（COM 號碼在「裝置管理員 → 連接埠」查）。
- Unity 端：樹莓派 IP 填 `127.0.0.1`（伺服器跟 Unity 在同一台電腦時）。Unity 和 `fake_unity.py` 都收 port 5006，同一台電腦一次只能開一個。
- 第一次執行時，Windows 防火牆可能會跳出詢問，請允許 Python 使用私人網路。

連線成功時，伺服器會印出：

```
INFO    io     arduino 握手完成
INFO    game   Arduino 已連上
INFO    io     pc 位址設為 127.0.0.1:5006
INFO    game   PC 已連上
```

握手之後伺服器就一直廣播 `STATE`（PC 每 200 ms、Arduino 每 1 秒），開局前是 `STATE,300,0,0,IDLE,0,0`。

兩支假程式的鍵盤操作（打完按 Enter）：

| 輸入 | 送出 | 哪一支 |
|---|---|---|
| `start`／`reset` | `DEBUG,START`／`DEBUG,RESET`（見下方「開局」） | 兩支都可以 |
| `fail BUTTON` | `FAIL,<自動編號>,BUTTON`（失誤 +1） | 假 Arduino（`BUTTON`、`MORSE`、`WIRES`、`FINAL` 只收 Arduino 送的） |
| `fail TRAP`、`solved UNLOCK` | `FAIL,<自動編號>,TRAP`…… | 假 Unity（`TRAP`、`UNLOCK` 只收 PC 送的） |
| `w` `a` `s` `d` | `DIR,UP`／`LEFT`／`DOWN`／`RIGHT` | 假 Arduino |
| `h` | `HELLO` | 假 Unity |
| 其他文字 | 原封不動送出，例如 `POT,50`；手打 `FAIL,1,BUTTON` 兩次可以測 seq 重送只回 `ACK` | 兩支都可以 |
| `q` | 結束 | 兩支都可以 |

- `STATE` 只在內容改變時印（倒數時大約每秒一行）；加 `--show-state` 每一行都印。
- 兩支都用 UTF-8 送，打中文可以測伺服器收到亂碼時會不會回 `ERR,?…` 並繼續執行。

## 開局（測試用：`DEBUG,START`）

正式由誰開局還沒定（PROTOCOL 第 6 節「開局、重開由誰觸發」）。在那之前先用**除錯指令**，**只寫在這份 README，不在協定裡**：

| 指令 | 什麼時候有效 | 結果 |
|---|---|---|
| `DEBUG,START` | `IDLE` 或 `OVER` | 開一局：送 `MODULES`、`GAME_START,<秒數>` 給 PC 和 Arduino，開始倒數 |
| `DEBUG,RESET` | 任何時候 | 回到 `IDLE`（不送 `GAME_OVER`），重新開始廣播 `STATE,<秒數>,0,0,IDLE,0,0` |

- 伺服器要加 `--debug` 才收；沒加的話只記 log、不理它（正式 demo 不要加）。
- PC（UDP）或 Arduino（Serial）哪一端送都可以：假 Unity、假 Arduino 打 `start`；組員可以在 Unity 加一個測試按鍵送 `DEBUG,START\n`。
- 遊戲中送 `DEBUG,START` 會被忽略（避免誤按），要重來先 `reset`。
- **真的 Unity 開著時**（它佔了 port 5006，假 Unity 開不起來），用假 Unity 的遙控器模式送 `start`：

  ```bash
  python tools/fake_unity.py --remote                 # 伺服器在同一台電腦
  python tools/fake_unity.py --remote --host <樹莓派 IP>
  ```

  遙控器模式不佔 5006、不送 `HELLO`，只把打的字送出去，收不到伺服器的回覆（回覆都送到 Unity）。

### v0.1 端到端測試（倒數同步）

1. 終端機 1：`python server.py --debug --arduino COM5`（真的 Arduino；還沒有就用假 Arduino）。
2. Unity 按 Play（樹莓派 IP 填 `127.0.0.1`），應該收到 `ACK,HELLO`、`STATE,300,0,0,IDLE,0,0`。
3. 終端機 2：`python tools/fake_unity.py --remote`，打 `start`。
4. TM1637 和 VR 畫面一起從 05:00 往下數；倒數到 0 時兩邊都收到 `GAME_OVER,LOSE,TIME`（PC 連送 3 次）。

## 目前做到哪（②）

| 已經有 | 還沒有（做到那一步才加） |
|---|---|
| 握手（PC、Arduino；Arduino 開機的 `HELLO` 也回 `ACK,HELLO`） | `CFG`、`MAP`、`POS`（③⑤；開局資料目前只有 `MODULES`） |
| 倒數；`STATE` 廣播（PC 200 ms、Arduino 1 s；`IDLE`、`OVER` 也送） | 平台移動（`DIR`）、尖刺球（`TRAP`、`FAIL,TRAP`）（③） |
| `FAIL,<seq>,BUTTON`／`MORSE` → `STRIKE`；滿 3 次 `GAME_OVER,LOSE,STRIKES` | 同步鎖（`POT`、`LEVER`）（④） |
| `SOLVED,<seq>,BUTTON`／`MORSE` → `solved_mask` | 進 `SYNC` 的條件、`DEFUSE`／`UNLOCK`／`FINAL`、拔線、勝利（⑤） |
| 每個事件都回 `ACK,<seq>`；依來源記錄 seq，重送只回 `ACK`；收到 `HELLO` 清掉該來源的紀錄 | 正式的開局方式（PROTOCOL 第 6 節） |
| 倒數歸零 `GAME_OVER,LOSE,TIME`（PC 連送 3 次） | |
| 遊戲中收到 `HELLO` 補送開局資料＋`STAGE`＋`STATE`；`OVER` 時最後再補 `GAME_OVER` | |
| 收到 `ERR` 只記 log、不回；送給 Arduino 的每行至少隔 5 ms | |

給 VR 端：v0.1 還沒有 `MAP`、`POS`、`CFG,SYNC`，所以 PROTOCOL 4.2 的「開局資料收齊檢查」會一直判定缺資料、每秒送一次 `HELLO`。伺服器會照常回應，不會出錯，只是 log 比較多；③⑤ 之前可以先關掉這項檢查。

## 在樹莓派上執行

```bash
cd rpi-server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml   # 把 serial.arduino.port 改成 /dev/serial/by-id/...
python server.py
```

- Raspberry Pi OS Bookworm 之後不允許直接用 pip 把套件裝進系統 Python，所以要先建立虛擬環境（venv）。
- 查詢序列埠：`ls /dev/serial/by-id/`。用 by-id 的路徑比 `/dev/ttyACM0` 穩定，不會因為插拔順序不同而讓 Arduino 和 MAX78000 對調。
- 讀不到序列埠（Permission denied）時：`sudo usermod -aG dialout $USER`，登出再登入。
- TODO（⑥）：開機自動啟動（systemd）、固定 IP。

## 設定檔

`config.yaml` 存放序列埠與網路設定，**不會被 commit**（已列在 `.gitignore`）。新增設定項目時，記得同步更新 `config.example.yaml`。

| 參數 | 說明 |
|---|---|
| `--config <檔案>` | 指定設定檔（預設 `config.yaml`，沒有就用 `config.example.yaml`） |
| `--arduino <位置>` | 覆蓋 `serial.arduino.port`，例如 `COM5`、`socket://127.0.0.1:7000` |
| `--log-level DEBUG` | 終端機也印出 `STATE`、`POT`、`LEVER` 這些頻繁的訊息 |
| `--debug` | 接受除錯指令 `DEBUG,START`、`DEBUG,RESET`（見「開局」）；正式 demo 不要加 |

`config.example.yaml` 裡跟遊戲有關的設定：

| 設定 | 預設 | 說明 |
|---|---|---|
| `game.time_limit_sec` | 300 | 倒數秒數；開局前的 `STATE` 也送這個值 |
| `game.max_strikes` | 3 | 失誤上限 |
| `game.state_interval_ms`／`arduino_state_interval_ms` | 200／1000 | `STATE` 廣播週期 |
| `features.morse` | true | 砍掉摩斯碼時改 false，`MODULES` 從 15 變 13 |
| `serial.arduino.line_gap_ms` | 5 | 連續送好幾行給 Arduino 時，每行至少隔幾 ms（Arduino 硬體接收緩衝只有 64 bytes） |

每次啟動都會在 `logs/` 開一個新的 log 檔，完整記錄每一行收發（含時間），debug 時看這個。`*.log` 不會被 commit。

## 測試

```bash
python -m pytest
```

不需要硬體：

- `tests/test_game.py`：遊戲邏輯（倒數、`STATE` 週期、失誤、seq、`GAME_OVER`、`HELLO` 補送），時間用假的，不用等。
- `tests/test_links.py`、`tests/test_server.py`：用本機 socket 假裝 Arduino 和 PC。`test_server.py` 會送中文、亂碼位元組、故意讓遊戲邏輯丟例外，也會用 2 秒的倒數跑完整一局（握手 → `DEBUG,START` → 失誤 → 重送 → `GAME_OVER` → `HELLO` 補抓），約 5 秒跑完。

## 架構

```
讀取執行緒（UDP／Arduino／MAX78000）──▶ queue ──▶ 主迴圈（每 20 ms）
                                                 ├─ game.handle(來源, 訊息, 時間)
                                                 └─ game.tick(時間)
                                                       ↓ 回傳「要送什麼、送給誰」
                                                    由各連線送出
```

- 每條連線一條讀取執行緒；遊戲邏輯只在主迴圈裡跑，不用處理鎖。
- 收到看不懂的行（含中文、亂碼）回 `ERR,<原始內容>`，原始內容只留可列印的 ASCII，其他換成 `?`。主迴圈處理每個事件時都會接住例外：記進 log、略過這一筆，伺服器繼續跑（demo 時當掉＝整局重來）。
- `crossdefuse/game.py` 只有邏輯，不碰網路和序列埠，所以可以直接用 pytest 測。
- 序列埠用 pyserial 的 `serial_for_url()` 開，所以 `/dev/serial/by-id/...`、`COM5`、`socket://...` 都能用，程式不用改。

## 檔案

| 檔案 | 說明 |
|---|---|
| `server.py` | 進入點：讀設定、開連線、跑主迴圈、回覆 `ERR` |
| `crossdefuse/protocol.py` | 一行指令的解析與組字串 |
| `crossdefuse/links.py` | UDP（PC）與 USB Serial（Arduino、MAX78000）：握手、斷線重連、送出佇列（每行間隔） |
| `crossdefuse/game.py` | 遊戲狀態機：階段、倒數、`STATE`、失誤、seq、`GAME_OVER`、`HELLO` 補送（地圖、同步鎖等依序加入，見「目前做到哪」） |
| `tools/fake_arduino.py` | 假 Arduino（鍵盤操作） |
| `tools/fake_unity.py` | 假 Unity（鍵盤操作；`--remote` 當遙控器） |
| `tools/keys.py` | 兩支假程式共用的快捷鍵 |
| `tests/` | pytest |
| `config.example.yaml` | 設定檔範本 |
| `requirements.txt`／`requirements-dev.txt` | Python 套件 |
