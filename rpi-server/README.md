# rpi-server/：樹莓派遊戲伺服器

遊戲的唯一狀態來源：倒數、失誤、每局隨機地圖、平台位置、模組是否解除，都由這裡決定；同時轉發 PC（Unity）與 Arduino 之間的訊息（原本選做的 MAX78000 語音控制平台 12/8 砍掉，沒有做）。指令格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md)。

樹莓派不接任何 GPIO 元件（點矩陣接在 Arduino Mega 上），只跑 Python，所以**整支伺服器可以在 PC（Windows）上執行和測試**，最後再搬到樹莓派。

## 環境

| 項目 | 版本 |
|---|---|
| Raspberry Pi 型號 | Raspberry Pi 4 Model B Rev 1.5（4 GB），向實驗室借用 |
| OS | 課程提供的映像：Raspberry Pi OS 2026-09-15（Debian 13 Trixie，64-bit，桌面版）；帳號 `rpi-class`、主機名稱 `rpi-01` |
| Python | 3.10 以上（樹莓派上是 Trixie 內建的 3.13.5；Windows PC 上測過 3.14） |
| 套件 | `requirements.txt`：pyserial、PyYAML；測試另外用 `requirements-dev.txt`：pytest |

## 在 PC（Windows）上執行

不需要任何硬體：用 `tools/fake_arduino.py` 假裝 Arduino、`tools/fake_unity.py` 假裝 Unity。VR 端開發時，可以把假 Unity 換成真的 Unity。

PC 要先裝 Python 3.10 以上（python.org）。第一次先建虛擬環境（在 repo 根目錄開 Git Bash）：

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
python tools/fake_unity.py         # 終端機 3：假 Unity，打 start 開局（要測 Unity 時改成在 Unity 按 Play）
```

- 沒有 `config.yaml` 時，`server.py` 會直接用 `config.example.yaml`，裡面的 Arduino 預設就是 `socket://127.0.0.1:7000`（假 Arduino）。
- 要接 USB 上的真 Arduino：`python server.py --arduino COM5`（COM 號碼在「裝置管理員 → 連接埠」查）。
- Unity 端：樹莓派 IP 填 `127.0.0.1`（伺服器跟 Unity 在同一台電腦時）；伺服器在樹莓派上時填 `172.20.10.14`（見「在樹莓派上執行」）。Unity 和 `fake_unity.py` 都收 port 5006，同一台電腦一次只能開一個。
- 第一次執行時，Windows 防火牆可能會跳出詢問，請允許 Python 使用私人網路。
- 第一次可以照下面「用兩支假程式玩完整一局」從開局走到勝利。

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
| `start`／`reset` | 假 Unity：`START,<自動編號>`／`RESET,<自動編號>`（跟 Unity 一樣，見下方「開局與重開」）。假 Arduino、假 Unity `--remote`：`DEBUG,START`／`DEBUG,RESET`（伺服器要加 `--debug`） | 兩支都可以 |
| `fail BUTTON`／`solved BUTTON` | `FAIL,<自動編號>,BUTTON`（按錯，失誤 +1）／`SOLVED,<自動編號>,BUTTON`（按鈕解開） | 假 Arduino（`BUTTON`、`MORSE`、`WIRES`、`FINAL` 只收 Arduino 送的） |
| `cut 2` | 拔第 2 條線（1–5＝紅、黃、綠、藍、白）：照收到的 `CFG,WIRES` 判，對了送 `SOLVED,<自動編號>,WIRES`、錯了送 `FAIL,<自動編號>,WIRES`（跟真的 Arduino 一樣由它判）。還沒收到 `CFG,WIRES` 時只印提示、不送 | 假 Arduino |
| `solved FINAL` | `SOLVED,<自動編號>,FINAL`（拆彈鑰匙 OFF → ON；結尾開著時 `FINAL` 才算） | 假 Arduino |
| `fail TRAP`、`solved UNLOCK` | `FAIL,<自動編號>,TRAP`……（`fail TRAP` 在 `EXPLORE` 算一次失誤，2 秒內再送不算；`solved UNLOCK`＝VR 拉下出口拉桿，結尾開著時 `UNLOCK` 才算） | 假 Unity（`TRAP`、`UNLOCK` 只收 PC 送的） |
| `w` `a` `s` `d` | `DIR,UP`／`LEFT`／`DOWN`／`RIGHT`（開局後在 `EXPLORE` 移動平台，每格要等 `move_time_ms`） | 假 Arduino |
| `pot 33` | `POT,33`（同步鎖旋鈕，0–100） | 假 Arduino（`POT` 只收 Arduino 送的） |
| `lever 67` | `LEVER,67`（VR 拉桿，0–100） | 假 Unity（`LEVER` 只收 PC 送的） |
| `aim` | 對準這局的同步鎖目標：假 Arduino 送旋鈕目標的 `POT`、假 Unity 送拉桿目標的 `LEVER`（目標從收到的 `CFG,SYNC` 算，`目標 × 100 / 9` 四捨五入）。還沒收到 `CFG,SYNC` 時只印提示、不送 | 兩支都可以 |
| `h` | `HELLO` | 假 Unity |
| 其他文字 | 原封不動送出，例如 `POT,50`；手打 `FAIL,1,BUTTON` 兩次可以測 seq 重送只回 `ACK` | 兩支都可以 |
| `stuck` | 假裝 Mega 卡在開機程式：之後收到的都不理（不回 `ACK,HELLO`）。伺服器約 5 秒後重新開埠，重新連上時自動恢復（見下方「Arduino 卡住的偵測」） | 假 Arduino |
| `q` | 結束 | 兩支都可以 |

- 假 Unity 的自動編號照 Unity 的做法，從啟動時的 Unix 毫秒開始（例如 `START,1795680000123`）；假 Arduino 從 1 開始。
- `STATE`、`POT`（`SYNC` 時伺服器每 200 ms 重送給 PC）只在內容改變時印（倒數時大約每秒一行）；加 `--show-state` 每一行都印。
- 收到 `MAP` 之後，每次收到 `POS` 兩支都會畫出地圖（`@` 平台、`T` 尖刺球、`1`／`2` 線索、`E` 出口），沒有點矩陣也能測平台移動。
- 兩支都用 UTF-8 送，打中文可以測伺服器收到亂碼時會不會回 `ERR,?…` 並繼續執行。

### 用兩支假程式玩完整一局

1. 終端機 1：`python server.py --seed 1`（`--seed` 讓每次的地圖、答案一樣；伺服器 log 會印「這局的答案」，裡面有同步鎖的兩個目標）。
2. 終端機 2：`python tools/fake_arduino.py`；終端機 3：`python tools/fake_unity.py`。
3. 假 Unity 打 `start`。兩支都會印出 `CFG,SYNC,<旋鈕目標>,<拉桿目標>` 和地圖。
4. 假 Arduino 用 `w` `a` `s` `d` 把平台（`@`）走到 `E`，再打 `solved BUTTON` → 兩支都收到 `STAGE,SYNC`（摩斯碼 12/8 已砍，`features.morse` 是 `false`，不用解）。
5. 假 Arduino 打 `aim`（或 `pot <值>`）→ 假 Unity 收到 `POT,<值>`，之後每 200 ms 重送（畫面上只印一次）。
6. 假 Unity 打 `aim`（或 `lever <值>`）→ 假 Arduino 收到 `LEVER,<值>`；同一個值再打一次，假 Arduino 不會再收到。
7. 兩邊都對準後 1.5 秒，兩支都收到 `STAGE,DEFUSE`，`STATE` 的 `solved_mask` 多了 4（例如按鈕＋同步鎖＝5）。中途打 `pot 0` 讓旋鈕跑掉，計時會重來（伺服器 log 印「計時重來」）。
8. 假 Arduino 打 `cut <線號>`。拔對（線號＝`CFG,WIRES` 的數字）：範本 `features.finale: true`（demo 設定）時兩支都收到 `STAGE,UNLOCK`，`STATE` 的 `solved_mask` 多 8（例如 13）→ 假 Unity 打 `solved UNLOCK`（VR 拉下出口拉桿）→ `STAGE,FINAL` → 假 Arduino 打 `solved FINAL`（拆彈鑰匙轉到 ON）→ 兩支都收到 `GAME_OVER,WIN,DEFUSED`（假 Unity 收 3 次），倒數停住。`UNLOCK`、`FINAL` 時倒數照跑，歸零一樣輸。拔錯：`GAME_OVER,LOSE,WIRE`（直接爆炸，不是失誤）。
9. 設定檔的 `features.finale` 改成 `false`（或沒寫這項）時沒有結尾：拔對線直接 `GAME_OVER,WIN,DEFUSED`。
10. 假 Unity 打 `reset` 回到 `IDLE`，可以再開一局。

### 接真的 Arduino（Mega）和 Unity

1. 終端機 1：`python server.py --arduino COM5`（Mega 用 USB 接 PC，COM 號碼在「裝置管理員 → 連接埠」查；Arduino IDE 的 Serial Monitor 要關掉）。
2. Unity 按 Play（樹莓派 IP 填 `127.0.0.1`），應該收到 `ACK,HELLO`、`STATE,300,0,0,IDLE,0,0`；TM1637、VR 都顯示 `05:00`。
3. 在 Unity 按 Start 開局：TM1637 和 VR 畫面一起從 05:00 往下數。
4. 在 Unity 按 Reset：兩邊收到 `STAGE,IDLE`，回到開局前的畫面。

## 開局與重開（PROTOCOL 4.8）

正式的開局、重開都由 **Unity** 送，不用加 `--debug`：

| 指令（PC → 樹莓派） | 什麼時候有效 | 結果 |
|---|---|---|
| `START,<seq>` | `IDLE` 或 `OVER` | 回 `ACK,<seq>`，開一局：產生隨機地圖、出題，送 `MODULES`、`CFG`（序號和各模組的答案）、`MAP`、`POS`、`GAME_START,<秒數>` 給 PC 和 Arduino，開始倒數 |
| `RESET,<seq>` | `IDLE` 以外 | 回 `ACK,<seq>`，結束這局（沒有勝負，不送 `GAME_OVER`），送 `STAGE,IDLE` 和一次 `STATE,<秒數>,0,0,IDLE,0,0` 給兩端，之後照常廣播 |

- 不管有沒有真的開局／重開，**一定回 `ACK,<seq>`**（遊戲中送 `START`、`IDLE` 時送 `RESET` 也一樣），Unity 才不會一直重送。有沒有開局看後面的 `GAME_START`、`STAGE`、`STATE`。
- `seq` 和 Unity 的 `SOLVED`／`FAIL` 共用同一組遞增編號，從 Unity 啟動時的 Unix 毫秒開始（PROTOCOL 4.4）。
- 伺服器記住開這局的 `START` 的 `seq`：PC 之後送來的 `SOLVED`、`FAIL`、`START`、`RESET` 只要比它小，就是上一局晚到的，只回 `ACK`、不處理（不會多算一次失誤，也不會把新的一局 `RESET` 掉）。
- `START` 只收 PC 送的；Arduino 送的只回 `ACK`。

### 測試用：除錯指令 `DEBUG,START`／`DEBUG,RESET`

**只寫在這份 README，不在協定裡**。伺服器要加 `--debug` 才收（沒加的話只記 log、不理它；正式 demo 不要加）。

- PC（UDP）或 Arduino（Serial）哪一端送都可以：假 Arduino 打 `start`／`reset` 送的就是這個。效果跟 `START`、`RESET` 一樣，但沒有 `seq`，不經過 seq 去重，也不改「這局 `START` 的 `seq`」。
- 遊戲中送 `DEBUG,START` 會被忽略（避免誤按），要重來先 `reset`。
- **真的 Unity 開著時**（它佔了 port 5006，假 Unity 開不起來），用假 Unity 的遙控器模式送 `start`：

  ```bash
  python server.py --debug                            # 伺服器要加 --debug
  python tools/fake_unity.py --remote                 # 伺服器在同一台電腦
  python tools/fake_unity.py --remote --host <樹莓派 IP>
  ```

  遙控器模式不佔 5006、不送 `HELLO`，只把打的字送出去，收不到伺服器的回覆（回覆都送到 Unity）。遙控器的 `start`／`reset` 送的是 `DEBUG,START`／`DEBUG,RESET`，**不要手打 `START,<seq>`**：遙控器比 Unity 晚啟動，編號比較大，用它開的這局裡 Unity 送的事件都會被當成上一局的而忽略。

### Arduino 卡住的偵測（PROTOCOL v0.5 4.1）

Mega 在遊戲中重開（按到 RESET、電壓不穩）時，開機程式只要一直收到資料就跳不回韌體，序列埠也沒斷。所以握手完成後，伺服器每 `serial.arduino.probe_interval_sec`（2 秒）對 Arduino 送一次 `HELLO`，Arduino 照舊回 `ACK,HELLO`（韌體不用改）；超過 `probe_timeout_sec`（5 秒）沒收到 `ACK,HELLO`（其他行不算），就停送、關掉序列埠馬上重新開（開埠會讓 Mega 重開，跟拔插 USB 一樣），等 `boot_wait_sec`、握手後補送整局。這段時間倒數照走、失誤和階段都不變，PC 照常收 `STATE`；從卡住到恢復約 8 秒。伺服器 log 會印 `arduino 5.0 秒沒收到 ACK,HELLO：停送、重新開埠（第 N 次）`。探測的 `HELLO`／`ACK,HELLO` 每 2 秒一次，只在 `--log-level DEBUG` 時印；假 Arduino 也只印第一次。

開埠後的 `boot_wait_sec` 期間，伺服器對 Arduino 什麼都不送（這時遊戲要送的 `LEVER`、`STRIKE`、開局資料直接丟掉，握手後會補送整局），免得剛重開的 Mega 又卡在開機程式。開埠後連握手都等了 `probe_timeout_sec` 還沒回 `ACK,HELLO`（開埠時 Mega 又重開了一次），一樣重新開埠，log 印 `arduino 握手 5.0 秒沒收到 ACK,HELLO：停送、重新開埠（第 N 次）`。Mega 根本不是這份韌體的話，就會每 7 秒左右重新開一次埠。

用假 Arduino 測：

1. 終端機 1：`python tools/fake_arduino.py`；終端機 2：`python server.py`；終端機 3：`python tools/fake_unity.py`，打 `start`。
2. 等 10 秒：假 Arduino 不會每 2 秒多印一行，伺服器也不會重新開埠。
3. 假 Arduino 打 `stuck`：約 5 秒後伺服器印上面那行 warning，假 Arduino 印「伺服器重新開埠了」，接著收到 `MODULES`、`CFG`、`MAP`、`POS`、`STAGE`、`STATE`；假 Unity 的倒數一直沒停。

接 Mega 驗收：遊戲中按 Mega 的 RESET 鍵，約 8 秒內 TM1637、LCD、點矩陣、失誤燈回到正確的樣子，PC 的倒數不中斷；再試一次拔插 USB。

## 現況（繳交版，協定 v0.5）

| 做好了 | 沒做 |
|---|---|
| 握手（PC、Arduino；Arduino 開機的 `HELLO` 也回 `ACK,HELLO`） | **語音控制平台**（MAX78000 的 `KW`、`features.platform_input: voice`、`serial.max78000`）：12/8 砍掉，收到 `KW` 只記 log |
| Unity 的 `START`／`RESET`（4.8）；測試用 `DEBUG,START`／`DEBUG,RESET`（`--debug`） | **摩斯碼的實體模組**：Arduino 沒做（12/8 砍掉），`features.morse` 一定是 `false`（`MODULES,13`）。伺服器這邊照協定做好了（出題、`CFG,MORSE`、`SOLVED`／`FAIL,MORSE`、地圖的線索 2），pytest 照樣測 |
| **Arduino 卡住的偵測**（v0.5 4.1）：握手後每 2 秒送 `HELLO` 探測，5 秒沒收到 `ACK,HELLO` 就停送、重新開埠、補送整局；倒數照走、不算失誤。只對 Arduino，MAX78000 不探測 | |
| 每局出題（`crossdefuse/puzzles.py`，照 `manuals/puzzle-rules.md`）：隨機 4 位數序號；`CFG,SERIAL` → `CFG,BUTTON`（序號第一位奇數 `TAP`、偶數 `HOLD`，顏色隨機、數字查燈色表）→ `CFG,MORSE`（啟用時；8 個單字隨機）→ `CFG,SYNC`（旋鈕、拉桿目標各 1–8、不一樣）→ `CFG,WIRES`（序號最後一位查拔線表）。伺服器 log 會印出這局的答案 | |
| **進 `SYNC`**（PROTOCOL 3.1）：啟用的 `BUTTON`、`MORSE` 都解除，而且平台停在 `E`、移動結束，才送 `STAGE,SYNC` 給兩端。平台剛移進 `E` 時等移動時間結束；平台本來就在 `E` 時，解除最後一個模組馬上送。進 `SYNC` 後方向鈕、按鈕、`FAIL,TRAP` 都不再有作用，倒數照跑 | |
| **同步鎖**（PROTOCOL 4.6）：`POT`（Arduino）、`LEVER`（PC）只在 `SYNC` 收，值是 0–100 的整數（不對回 `ERR`）。`POT` 收到就轉給 PC，之後每次送 `STATE` 給 PC 後面都接著重送最新的 `POT`；`LEVER` 跟上次轉送的值不同才轉給 Arduino。兩邊都在目標 ±`sync.tolerance_steps` 格（0.5）以內、一起維持 `sync.hold_ms`（1.5 秒）→ `solved_mask` 加 4（bit 2）、送 `STAGE,DEFUSE` 給兩端；任一邊離開範圍就重新計時，沒對準不算失誤。樹莓派不另外送 `SOLVED`，Unity、Arduino 看 `STAGE,DEFUSE` 和 `STATE` 的 `solved_mask`。Arduino 重開（`HELLO`）時清掉最新的 `POT`，計時重來，等 Arduino 回到 `SYNC` 重送目前值 | |
| **拔線、結尾、勝利**（PROTOCOL 3.1、4.4）：`SOLVED`／`FAIL,<seq>,WIRES`（Arduino 判）只在 `DEFUSE` 算。拔對：`solved_mask` 加 8（bit 3）；`features.finale: false` 時直接 `GAME_OVER,WIN,DEFUSED`，倒數停在這一刻；`true` 時進 `UNLOCK`（送 `STAGE,UNLOCK`）→ PC 的 `SOLVED,<seq>,UNLOCK`（只在 `UNLOCK` 算）→ `FINAL`（送 `STAGE,FINAL`）→ Arduino 的 `SOLVED,<seq>,FINAL`（只在 `FINAL` 算）→ `GAME_OVER,WIN,DEFUSED`。拔錯：`GAME_OVER,LOSE,WIRE`（直接爆炸，不是失誤）。`UNLOCK`、`FINAL` 時倒數照跑，歸零 `GAME_OVER,LOSE,TIME`。不在該階段、從不對的那一端送來的都只回 `ACK` | |
| 每局隨機地圖（`crossdefuse/mapgen.py`）：8×8、12 顆尖刺球、線索 1（按鈕）2（摩斯碼；`features.morse: false` 時只放 1）；起點在最下列、一定是空格，出口在最上列、只有一個；BFS 保證不經過尖刺球也到得了出口和線索，而且最短路上一定有尖刺球。`--seed` 固定地圖 | |
| 開局送 `MAP`、`POS`；`DIR`（Arduino）移動平台：只在 `EXPLORE`，移動中（`game.move_time_ms`）忽略新的方向，撞牆不動、不送訊息，移動了送 `POS` 給兩端；尖刺球格跟一般格子一樣；`STATE` 帶平台座標；`HELLO` 補送的是平台現在的位置 | |
| 倒數；`STATE` 廣播（PC 200 ms、Arduino 1 s；`IDLE`、`OVER` 也送） | |
| `FAIL,<seq>,BUTTON`／`MORSE` → `STRIKE`；滿 3 次 `GAME_OVER,LOSE,STRIKES` | |
| `SOLVED,<seq>,BUTTON`／`MORSE` → `solved_mask` | |
| 尖刺球 `FAIL,<seq>,TRAP`（PC）：只在 `EXPLORE` 算失誤，距離上一次算失誤的不到 `trap.cooldown_ms` 不算；平台不退回 | |
| 每個事件、`START`、`RESET` 都回 `ACK,<seq>`；依來源記錄 seq，重送只回 `ACK`。開新局不清紀錄；Arduino 的 `HELLO`（或重新開埠）清 Arduino 的紀錄，PC 的 `HELLO` 不清 | |
| PC 送來的 `seq` 比這局 `START` 小：上一局晚到的，只回 `ACK` | |
| 倒數歸零 `GAME_OVER,LOSE,TIME`（PC 連送 3 次） | |
| 遊戲中收到 `HELLO` 補送開局資料＋`STAGE`＋`STATE`；`OVER` 時最後再補 `GAME_OVER` | |
| 收到 `ERR` 只記 log、不回；送給 Arduino 的每行至少隔 5 ms | |
| **樹莓派開機自動啟動**（systemd，`deploy/cross-defuse.service`）：當掉或被 `kill` 2 秒後自己重開；SIGTERM 時正常結束；UDP port 被佔用時提示先停掉服務 | |

demo 設定就是 `config.example.yaml`：`features.morse: false`（`MODULES,13`）、`features.finale: true`（拔對線 → `UNLOCK`：VR 拉下出口拉桿 → `FINAL`：轉拆彈鑰匙 → 勝利）。

## 在樹莓派上執行

### 網路：iPhone 熱點、樹莓派固定 `172.20.10.14`

- PC 和樹莓派都連 iPhone 熱點 `iPhoneOuO`（demo 也用這個；學校 Wi-Fi 可能擋裝置之間互連）。
- 樹莓派在熱點上固定是 **`172.20.10.14`**，Unity 的 Server Address 填這個。**Unity 只能填 IP**（IPv4），不支援 `rpi-01.local` 這種主機名稱；`rpi-01.local` 只能用在 `ssh`、`ping`、`scp`。
- iPhone：個人熱點打開「**最大化相容性**」。開樹莓派前先打開「個人熱點」畫面，等它連上再離開（新裝置第一次連要停在這個畫面；沒有裝置連著一陣子，熱點會停止廣播）。
- **Windows 防火牆**：Windows 會把熱點當成「公用網路」，擋掉樹莓派送給 PC 的 UDP（5006）。症狀是樹莓派的 log 有 `pc 位址設為 172.20.10.x:5006`，PC 卻什麼都收不到。處理：設定 → 網路和網際網路 → Wi-Fi → `iPhoneOuO` →「網路設定檔類型」選**私人網路**；防火牆詢問時讓 Python 使用私人網路。
- 確認連得到（PC 的 Git Bash）：`ping -4 172.20.10.14`、`ping -4 rpi-01.local`。

固定 IP 的做法：iPhone 熱點的網段固定是 `172.20.10.0/28`，所以在熱點的連線設定加第二個固定位址（DHCP 照常拿另一個位址，設錯也不會斷線）；`autoconnect-priority` 讓熱點優先於實驗室 Wi-Fi。換成另一支 iPhone 的熱點時，先連上，再把 `iPhoneOuO` 換成新熱點的名稱重做一次：

```bash
sudo nmcli device wifi connect "<熱點名稱>" password "<密碼>"     # 新熱點才需要
sudo nmcli connection modify iPhoneOuO ipv4.addresses 172.20.10.14/28 connection.autoconnect-priority 10
sudo nmcli connection up iPhoneOuO
hostname -I                     # 要看到 172.20.10.14
```

Android 熱點的網段每次開都可能不同，不能這樣固定：先用 `ssh rpi-class@rpi-01.local` 連進去，`hostname -I` 查出 IP，再把這個 IP 填進 Unity（Unity 不支援 `rpi-01.local`）。

**熱點出問題時（救援）**：用網路線直連筆電和樹莓派。樹莓派的有線網路固定是 `192.168.222.222`（課程設定，**不要改**）；筆電的有線網卡要手動設成同一段，課程用的是 `192.168.222.100`、子網路遮罩 `255.255.255.0`、不填閘道（Windows：設定 → 網路和網際網路 → 乙太網路 → IP 指派 → 編輯 → 手動）；在 Git Bash 跑 `ipconfig` 看「乙太網路」的 IPv4 可以確認。接好後 `ssh rpi-class@192.168.222.222`。

### 連進樹莓派

- 開發用 VS Code 的 Remote - SSH 擴充功能：F1 →「Remote-SSH: Connect to Host…」→「+ Add New SSH Host」→ `ssh rpi-class@172.20.10.14`。
- Git Bash 打 `ssh` 出現 `command not found`：安裝 Git 時選了「Use external OpenSSH」，Git Bash 沒有附 ssh。改用 Windows 內建的 OpenSSH：

  ```bash
  echo 'export PATH="$PATH:/c/Windows/System32/OpenSSH"' >> ~/.bashrc
  source ~/.bashrc
  ssh -V                          # OpenSSH_for_Windows_...
  ```

- 樹莓派上的終端機提示字元是 `rpi-class@rpi-01:~ $`；在 VS Code 按 Ctrl+` 開。

### 把程式放上去（第一次和每次更新都一樣）

repo 是 private，不在借來的樹莓派上登入 GitHub、`git clone`，改成從 PC 傳 dev 的 `rpi-server/` 過去。

PC（Git Bash，在 repo 根目錄）：

```bash
git fetch origin
git log -1 --oneline origin/dev                       # 確認版本
git -c core.autocrlf=false archive -o ~/rpi-server.tar origin/dev rpi-server
scp ~/rpi-server.tar rpi-class@172.20.10.14:          # 最後的冒號不能漏
```

樹莓派：

```bash
mkdir -p ~/cross-defuse
tar -xf ~/rpi-server.tar -C ~/cross-defuse && rm ~/rpi-server.tar
```

- `git archive` 打包的是 GitHub 上 dev 的版本，PC 上的 `.venv`、log、還沒 commit 的改動都不會帶過去；不用切分支。
- 一定要加 `-c core.autocrlf=false`，不然 Windows 上打包出來的檔案是 CRLF 換行。
- 更新時重做一次就好：樹莓派上的 `.venv`、`config.yaml`、`logs/` 不在壓縮檔裡，會保留。dev 刪掉的檔案不會跟著刪，要自己刪。

### 第一次安裝與執行

```bash
cd ~/cross-defuse/rpi-server
python3 -m venv .venv
source .venv/bin/activate          # 每開一個新的終端機都要先 cd 再啟用
pip install -r requirements-dev.txt
python -m pytest -q                # 預期 197 passed
cp config.example.yaml config.yaml # 接 Mega 時把 serial.arduino.port 改成 /dev/serial/by-id/...
python server.py
```

- Raspberry Pi OS Bookworm 之後（Trixie 也一樣）不允許直接用 pip 把套件裝進系統 Python，所以要先建立虛擬環境（venv）。`pip install` 需要網路，熱點要開著。
- 只要執行、不跑測試的話，裝 `requirements.txt` 就夠了。
- 已經有 `config.yaml` 的話（之前裝過），用 `diff config.example.yaml config.yaml` 看範本新增了哪些設定，補進去。**特別是 `features.finale`**：範本是 `true`（demo 設定），舊的 `config.yaml` 沒寫這項就是 `false`，拔對線會直接贏、沒有結尾。其他沒寫的設定，程式的預設值都跟範本一樣（`features.morse` 沒寫也是 `false`）。
- 還沒有 Mega 時，在樹莓派上另開一個終端機跑 `python tools/fake_arduino.py`，PC 上跑 `python tools/fake_unity.py --host 172.20.10.14`，打 `start` 開局（送 `START,<seq>`）。失誤要從**假 Arduino** 打 `fail BUTTON`（中間是空格；從假 Unity 送會被忽略，只回 `ACK`）。
- 查詢序列埠：`ls /dev/serial/by-id/`。用 by-id 的路徑比 `/dev/ttyACM0` 穩定，不會因為插拔順序不同而讓 Arduino 和 MAX78000 對調。
- 讀不到序列埠（Permission denied）時：`sudo usermod -aG dialout $USER`，登出再登入（`groups` 要看得到 `dialout`）。
- 供電：`vcgencmd get_throttled` 要是 `throttled=0x0`（`0x50000` 代表開機後曾經電壓不足，`0x50005` 是現在就不足）。實測：只跑伺服器時，原廠變壓器、5V 2A 行動電源都是 `0x0`；11/29 行動電源接上 Mega 和全部模組連玩 3 局也是 `0x0`（測法見下面「電源實測」）。
- 拔電前先 `sudo poweroff`，等綠燈不再閃。
- 開機自動啟動見下一節。

## 正式部署：開機自動啟動（systemd）

樹莓派開機後，systemd 會在背景啟動伺服器（服務名稱 `cross-defuse`，設定在 `deploy/cross-defuse.service`）。不用 SSH 進去，Unity 就連得上、可以開局；伺服器不管怎麼結束（當掉、被 `kill`），2 秒後都會自動重開。正式開局由 Unity 送 `START`，所以服務**不加 `--debug`**。

### 第一次設定（只做一次）

先照上一節裝好 `.venv`、`config.yaml`，再：

```bash
cd ~/cross-defuse/rpi-server
ls /dev/serial/by-id/                          # Mega 要接著，記下名字
nano config.yaml                               # serial.arduino.port 改成 /dev/serial/by-id/<Mega 的名字>
grep -n "port:" config.yaml                    # 確認 arduino 那行改好了
groups                                         # 要看得到 dialout（手動跑才需要；服務本身會加 dialout）
sudo cp deploy/cross-defuse.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now cross-defuse       # 設成開機自動啟動，並且現在就啟動
systemctl status cross-defuse --no-pager       # 要看到 active (running)
```

- `config.yaml` 改成 Mega 之後，手動跑假 Arduino 要加 `--arduino socket://127.0.0.1:7000`。
- 服務檔裡的路徑寫死成 `/home/rpi-class/cross-defuse/rpi-server`（課程映像的帳號）。換帳號或換位置要改服務檔。
- 更新程式（「把程式放上去」那一節）之後要 `sudo systemctl restart cross-defuse`，新版才會生效。如果 `deploy/cross-defuse.service` 也改了，要重新 `cp` 再 `daemon-reload`。

### 開機到能玩（每次 demo）

1. **先開 iPhone 熱點**，停在「個人熱點」畫面。熱點要比樹莓派先開，原因見下面「開機順序」。
2. 炸彈盒接電：照 `hardware/README.md` 供電第 10 點，**先插好所有線**（行動電源 A 口→樹莓派、B 口→電源軌、樹莓派→Mega 的 USB），**最後才按行動電源的開關**。
3. 等大約 1 分鐘：樹莓派開機、服務啟動、Mega 握手完成後，TM1637 會顯示 `05:00`。
4. PC 連熱點，Unity 的 Server Address 填 `172.20.10.14`，按 Play，VR 顯示 `05:00`。
5. 在 Unity 按 Start 開局。

連不上時：PC `ping -4 172.20.10.14` 不通，就是網路問題（見下面的開機順序）；通了但 VR 還是 `--:--`，就看 log（見下面「看 log」）。

### 開機順序

- **熱點要比樹莓派先開。** 樹莓派開機時找不到熱點，附近又有實驗室的 `MIRAI609`，就會連過去，之後熱點才開也不會自己換回來，Unity 就連不到 `172.20.10.14`。補救：用網路線連進去（`ssh rpi-class@192.168.222.222`）執行 `sudo nmcli connection up iPhoneOuO`，或者先開熱點再重開樹莓派。附近沒有 `MIRAI609` 的話，樹莓派通常會在熱點出現後自己連上，但可能要等一兩分鐘。
- 伺服器不在乎樹莓派連的是哪個網路：樹莓派一連上熱點，Unity 送 `HELLO` 就能用，不用重開服務。
- **Mega 晚接、中途拔插 USB，伺服器這邊都沒關係**（但電源軌沒電時不要讓 Mega 有電，見 `hardware/README.md` 供電第 10 點）。Mega 沒接時，log 會印一次 `arduino 打不開 …（每 1 秒重試）`；插上之後約 1 秒開埠，再等 2 秒握手，不用重開服務。

### 看 log

```bash
journalctl -u cross-defuse -f                 # 即時看（Ctrl+C 離開，服務不會停）
journalctl -u cross-defuse -b                 # 這次開機以來的全部
journalctl -u cross-defuse --since "10 min ago"
systemctl status cross-defuse --no-pager      # 有沒有在跑、重開過幾次、最後幾行 log
ls -t logs/ | head -3                         # 每次啟動一個檔，最新的在最上面
less logs/$(ls -t logs/ | head -1)            # 檔案裡連 STATE、POT 都有（DEBUG），journal 只有 INFO
```

- `journalctl` 看不到東西時加 `sudo`。
- 樹莓派沒有時鐘電池，要等連上有網路的熱點對時以後，時間才會準。沒網路時，log 的時間可能停在上次關機附近，要對時間的話看 `journalctl` 的開機紀錄（`-b`）。
- `systemctl status` 顯示 `failed`（`start-limit-hit`），代表 120 秒內重開了 10 次都起不來，通常是 `config.yaml` 寫錯。先看 `journalctl -u cross-defuse -n 30` 找原因，改好以後執行 `sudo systemctl reset-failed cross-defuse && sudo systemctl start cross-defuse`。

### 暫時停掉服務、改成手動跑（例如要用遙控器 `--debug`）

```bash
sudo systemctl stop cross-defuse               # 停掉背景的伺服器（重開機之前不會再自己起來）
cd ~/cross-defuse/rpi-server && source .venv/bin/activate
python server.py --debug                       # 手動跑，可以用 fake_unity --remote；要假 Arduino 再加 --arduino socket://127.0.0.1:7000
# 用完按 Ctrl+C，再把服務開回來：
sudo systemctl start cross-defuse
```

- 沒有先停服務就手動跑，會看到 `開不了 UDP port 5005 … 先 sudo systemctl stop cross-defuse`。
- `stop` 的效果只維持到下次開機。整段時間都不想讓它自動啟動：`sudo systemctl disable --now cross-defuse`；恢復：`sudo systemctl enable --now cross-defuse`。
- `python -m pytest` 在服務執行中也可以跑：測試用的都是自己的 port。

### 關機

SSH 進去執行 `sudo poweroff`，等樹莓派的綠燈不再閃，才拔行動電源。直接拔電可能弄壞 SD 卡。

### 部署驗收

- **斷電重開**：`sudo poweroff` → 拔電 → 先開熱點再接電 → **不要 SSH**，Unity 直接 Play，要顯示 `05:00` 而且能 Start。
- **被 kill 會自己重開**（在 `IDLE` 測。伺服器重開＝這局的狀態沒了，要重新 Start）：
  ```bash
  systemctl show -p MainPID -p NRestarts cross-defuse     # 記下 PID 和次數
  sudo kill $(systemctl show -p MainPID --value cross-defuse)      # SIGTERM
  sleep 4; systemctl show -p MainPID -p NRestarts cross-defuse     # PID 換了、NRestarts +1
  sudo kill -9 $(systemctl show -p MainPID --value cross-defuse)   # 當掉的情況
  sleep 4; systemctl show -p MainPID -p NRestarts cross-defuse
  ```
  每次 kill 之後，log 會出現新的「伺服器啟動」。Mega 會被重新開埠（會重開一次），2 秒後握手；Unity 1 秒沒收到 `STATE` 會重送 `HELLO`，VR 回到 `05:00`。`sudo systemctl stop` 停掉的不會重開，這是正常的。

### 電源實測（全部模組接上）

1. 行動電源充飽電。A 口（5V 3A）接樹莓派，B 口經轉接板接電源軌，不接原廠變壓器。
2. 開機後另開一個 SSH 終端機，一直看著：`watch -n 2 'vcgencmd get_throttled; vcgencmd measure_temp'`。
3. 玩一整局：方向鈕移動平台、按鈕、同步鎖（SG90 跟著 VR 拉桿轉）、拔線。結束時 `get_throttled` 要是 `0x0`。`0x50000` 代表開機以來曾經電壓不足，`0x50005` 代表現在就不足。
4. **低電流自動斷電**：開機後停在 `IDLE`，什麼都不碰，靜置 10 分鐘，每隔幾分鐘看一次 TM1637、點矩陣、LCD 還亮不亮；一局結束後（`OVER`）也照樣放 10 分鐘。電源軌平常只吃約 30 mA，B 口比較容易被行動電源當成沒在用而關掉。這時模組會全暗，但樹莓派和 Mega 還在跑。發生的話，換一顆有「小電流模式」的行動電源，或在電源軌加一個固定負載（見 `hardware/README.md`「行動電源怎麼選」）。

## 設定檔

`config.yaml` 存放序列埠與網路設定，**不會被 commit**（已列在 `.gitignore`）。新增設定項目時，記得同步更新 `config.example.yaml`。

| 參數 | 說明 |
|---|---|
| `--config <檔案>` | 指定設定檔（預設 `config.yaml`，沒有就用 `config.example.yaml`） |
| `--arduino <位置>` | 覆蓋 `serial.arduino.port`，例如 `COM5`、`socket://127.0.0.1:7000` |
| `--log-level DEBUG` | 終端機也印出 `STATE`、`POT`、`LEVER` 和探測的 `HELLO`／`ACK,HELLO` 這些頻繁的訊息 |
| `--seed <整數>` | 固定地圖的亂數種子：同一個種子、同樣的開局順序就是同樣的地圖（測試、重現問題用）；沒加就每次隨機 |
| `--debug` | 另外接受除錯指令 `DEBUG,START`、`DEBUG,RESET`（見「開局與重開」）；Unity 送 `START`／`RESET` 不需要，正式 demo 不要加 |

`config.example.yaml` 的設定（`network` 的 port 5005／5006、`log` 照範本就好；`serial.arduino.port` 見上面）：

| 設定 | 預設 | 說明 |
|---|---|---|
| `game.time_limit_sec` | 300 | 倒數秒數；開局前的 `STATE` 也送這個值 |
| `game.max_strikes` | 3 | 失誤上限 |
| `game.state_interval_ms`／`arduino_state_interval_ms` | 200／1000 | `STATE` 廣播週期 |
| `game.move_time_ms` | 1000 | 平台移一格的時間；這段時間內再收到方向不理（VR 平台慢慢移，避免暈眩） |
| `features.platform_input` | buttons | 平台的方向輸入：`buttons`（方向鈕 `DIR`）。`voice`（MAX78000 語音 `KW`）未實作，改成 `voice` 平台就不能動 |
| `features.morse` | false | 摩斯碼。12/8 砍掉，Arduino 沒有這個模組，**一定要 false**（`MODULES` 送 13）；開了會送 15，永遠進不了 `SYNC`。設定檔沒寫這一項時也是 false |
| `features.finale` | true | 結尾（`UNLOCK`：VR 拉下出口拉桿 → `FINAL`：鑰匙盒解鎖、轉拆彈鑰匙）。範本是 demo 設定 true；false 時拔對線直接 `GAME_OVER,WIN,DEFUSED`。設定檔沒寫這一項時是 false |
| `trap.cooldown_ms` | 2000 | `FAIL,TRAP` 算一次失誤後，這段時間內再收到只回 `ACK`（保險；Unity 自己有約 2 秒無敵） |
| `sync.tolerance_steps` | 0.5 | 同步鎖：旋鈕、拉桿在目標 ± 幾格（刻度 0–9）以內算對準；0.5 格＝±10°＝0–100 的約 ±5.6。試玩後調整 |
| `sync.hold_ms` | 1500 | 同步鎖：兩邊要一起對準維持多久才解開（中途離開範圍就重新計時）。試玩後調整 |
| `serial.arduino.boot_wait_sec` | 2.0 | 開埠後等多久才送 `HELLO`（開埠會讓 Mega 重開；這段時間什麼都不送） |
| `serial.arduino.line_gap_ms` | 5 | 連續送好幾行給 Arduino 時，每行至少隔幾 ms（Arduino 硬體接收緩衝只有 64 bytes） |
| `serial.arduino.probe_interval_sec` | 2.0 | 握手後每幾秒送一次 `HELLO` 探測 Arduino 有沒有卡在開機程式（PROTOCOL v0.5 4.1）；0＝不探測 |
| `serial.arduino.probe_timeout_sec` | 5.0 | 幾秒沒收到 `ACK,HELLO` 就當作卡住：停送、重新開埠、補送整局。要大於 `probe_interval_sec` 的 2 倍，不然啟動時會警告 |
| `serial.max78000.enabled` | false | MAX78000 語音控制平台：12/8 砍掉、未實作，保持 `false` |

每次啟動都會在 `logs/` 開一個新的 log 檔，完整記錄每一行收發（含時間），debug 時看這個。`*.log` 不會被 commit。

## 測試

```bash
python -m pytest
```

- 樹莓派（Linux）預期 197 passed；Windows 是 196 passed、1 skipped（SIGTERM 那項只在 Linux 測）。
- 沒裝 pyserial 時，用到序列埠的 12 項（`test_links.py`、`test_server.py` 的 socket 測試、SIGTERM）會跳過，不算失敗；照上面裝 `requirements-dev.txt` 就有。

不需要硬體：

- `tests/test_game.py`：遊戲邏輯（`START`／`RESET`、開局的 `CFG`／`MAP`／`POS`、進 `SYNC` 的三個條件、同步鎖（`POT`／`LEVER` 轉送與重送、±0.5 格的邊界、維持 1.5 秒、離開範圍重新計時、Arduino 重開）、拔線與結尾（拔對直接贏或進 `UNLOCK`／`FINAL`、拔錯爆炸、每一步只在自己的階段算、結尾階段倒數歸零、`HELLO` 補送、`RESET`）、`DIR` 移動與移動時間、`--seed`、設定檔漏寫 `features.morse` 也當作關、倒數、`STATE` 週期、失誤、尖刺球冷卻、seq 與上一局晚到的事件、`GAME_OVER`、`HELLO` 補送、`LEVER`／`POT` 快取），時間用假的，不用等。
- `tests/test_puzzles.py`：出題（規則表的例子、每種顏色／單字／序號頭尾都抽得到、同步鎖兩個目標不一樣、`CFG` 的順序與格式）。
- `tests/test_mapgen.py`：地圖生成（1000 個種子都合格：起點是空格、只有一個 `E`、有安全路線、最短路上有尖刺球）與平台移動（尖刺球格照常移動、撞牆不動）。
- `tests/test_tools.py`：假程式的快捷鍵（假 Unity 的 `start` 送 `START,<seq>`；`pot`／`lever`／`aim`，`aim` 送的值一定在 ±0.5 格內；`cut N` 照 `CFG,WIRES` 判對錯）、地圖顯示、`STATE`／`POT` 不洗版。
- `tests/test_links.py`、`tests/test_server.py`：用本機 socket 假裝 Arduino 和 PC。`test_links.py` 也測探測（有回 `ACK,HELLO` 時照間隔送、不重開；不回或只回別的行時逾時才重新開埠、馬上重新握手；間隔設 0 不探測），以及開埠後的 `boot_wait` 什麼都不送、連握手都沒回時也重新開埠。`test_server.py` 會送中文、亂碼位元組、故意讓遊戲邏輯丟例外，也會用 2 秒的倒數跑完整一局（握手 → `START`（`--seed` 固定地圖）→ `DIR` 移動平台 → 失誤 → 重送 → `GAME_OVER` → `HELLO` 補抓到平台現在的位置），再測一次 `START` → `RESET`，以及同步鎖從頭到尾（走到 `E` → 解完模組 → `SYNC` → `POT` 轉送與重送、`LEVER` 只轉一次 → `STAGE,DEFUSE` → 拔對線 → `GAME_OVER,WIN,DEFUSED`），以及遊戲中假 Arduino 卡住 → 重新開埠 → 補送整局、PC 的 `STATE` 沒斷，全部約 20 秒跑完。
- `tests/test_deploy.py`：`deploy/cross-defuse.service` 的內容（用 `.venv` 跑、不加 `--debug`、`Restart=always`、dialout、開機啟動）；另外把 `server.py` 開成子行程，測 SIGTERM 會正常結束（記一行 log、結束碼 0；Windows 跳過），以及 UDP port 被佔用時提示先停掉服務；`config.example.yaml` 是 demo 設定（摩斯碼關、結尾開）。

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
| `crossdefuse/links.py` | UDP（PC）與 USB Serial（Arduino、MAX78000）：握手、斷線重連、送出佇列（每行間隔）、Arduino 卡住的探測與重新開埠 |
| `crossdefuse/game.py` | 遊戲狀態機：階段、倒數、`STATE`、失誤、seq、`GAME_OVER`、`HELLO` 補送、平台移動、同步鎖、拔線、結尾、勝負 |
| `crossdefuse/mapgen.py` | 隨機地圖＋BFS 檢查＋平台移動（`move()`），只有邏輯 |
| `crossdefuse/puzzles.py` | 每局出題：序號與各模組答案（規則表寫成資料），只有邏輯 |
| `tools/fake_arduino.py` | 假 Arduino（鍵盤操作） |
| `tools/fake_unity.py` | 假 Unity（鍵盤操作；`--remote` 當遙控器） |
| `tools/keys.py` | 兩支假程式共用的快捷鍵 |
| `tests/` | pytest |
| `config.example.yaml` | 設定檔範本 |
| `pytest.ini` | pytest 設定（測試在 `tests/`、從 `rpi-server/` import） |
| `deploy/cross-defuse.service` | systemd 服務檔：樹莓派開機自動啟動、結束了自動重開（見「正式部署」） |
| `requirements.txt`／`requirements-dev.txt` | Python 套件 |

## 開發順序

程式註解（例如 `game.py` 開頭）和 `deploy/cross-defuse.service` 裡的 ①–⑥ 是開發順序，每一步一條分支、一個 PR，都已合併到 `dev`。④ 排在 ⑤a 後面，是因為 Arduino 先做按鈕、同步鎖延後。

| 步驟 | 分支 | 內容 | PR |
|---|---|---|---|
| ① | `feature/rpi-server-base` | 架構、設定檔、協定解析、UDP／Serial 握手與重連、兩支假程式 | #10 |
| ② | `feature/rpi-game-loop` | 倒數、`STATE`、失誤、seq 與 `ACK`、`GAME_OVER`、`HELLO` 補送；送給 Arduino 每行隔 5 ms | #11 |
| 部署 | `docs/rpi-deploy` | README：在樹莓派上執行（熱點、固定 IP、傳檔） | #17 |
| v0.4 | `feature/rpi-protocol-v0.4` | 協定 v0.4：Unity 的 `START`／`RESET`、seq 新規則、尖刺球冷卻、`features.finale` | #22 |
| ③ | `feature/rpi-map-platform` | 隨機地圖（`mapgen.py`）、`MAP`／`POS`、方向鈕移動平台、`--seed` | #23 |
| ⑤a | `feature/rpi-puzzles` | 出題（`puzzles.py`）、進 `SYNC` 的三個條件 | #25 |
| ④ | `feature/rpi-sync` | 同步鎖：`POT`／`LEVER` 轉送、一起對準 1.5 秒 → `DEFUSE` | #27 |
| ⑤ | `feature/rpi-stages` | 拔線、結尾（`UNLOCK`、`FINAL`）、勝負 | #33 |
| v0.5 | `feature/rpi-probe` | 協定 v0.5：Arduino 卡在開機程式的偵測與重新開埠 | #36 |
| ⑥ | `feature/rpi-deploy` | systemd 開機自動啟動、SIGTERM 正常結束、正式部署的說明 | #38 |
| 修正 | `fix/rpi-boot-wait` | 開埠後 `boot_wait` 真的什麼都不送、握手逾時也重新開埠；摩斯碼預設關、範本開結尾 | #47 |
