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
python server.py                   # 終端機 2：伺服器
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
INFO    game   PC 和 Arduino 都連上了，可以開局
```

假 Arduino 的鍵盤操作：`w` `a` `s` `d` 送方向鈕，其他文字原封不動送出（例如 `POT,50`），`q` 結束。假 Unity：`h` 再送一次 HELLO，其他文字原封不動送出。兩支都用 UTF-8 送，打中文可以測伺服器收到亂碼時會不會回 `ERR,?…` 並繼續執行。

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

每次啟動都會在 `logs/` 開一個新的 log 檔，完整記錄每一行收發（含時間），debug 時看這個。`*.log` 不會被 commit。

## 測試

```bash
python -m pytest
```

不需要硬體：`tests/test_links.py`、`tests/test_server.py` 用本機 socket 假裝 Arduino 和 PC。`test_server.py` 會送中文、亂碼位元組，並故意讓遊戲邏輯丟例外，確認伺服器回 `ERR` 而且不會當掉。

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
| `crossdefuse/links.py` | UDP（PC）與 USB Serial（Arduino、MAX78000）：握手、斷線重連 |
| `crossdefuse/game.py` | 遊戲狀態機（目前只有握手；倒數、地圖、同步鎖等依序加入） |
| `tools/fake_arduino.py` | 假 Arduino（鍵盤操作） |
| `tools/fake_unity.py` | 假 Unity（鍵盤操作） |
| `tests/` | pytest |
| `config.example.yaml` | 設定檔範本 |
| `requirements.txt`／`requirements-dev.txt` | Python 套件 |
