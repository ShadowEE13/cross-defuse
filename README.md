# Cross Defuse：虛實同步拆彈

> 國立陽明交通大學 電機工程學系｜機電整合與延展實境實驗（Mechatronics and XR Lab）2026 期末專題

兩位玩家在同一個房間合作拆一顆炸彈。VR 玩家戴著 Meta Quest 3S，站在一座會移動的平台上，困在 8×8 的格子密室裡；實體玩家手上是一顆 Arduino 實體炸彈，面板上的點矩陣顯示整張地圖，方向鈕控制 VR 玩家腳下的平台。兩人只看得到一半的資訊：實體玩家看得到地圖卻看不到牆上的規則，VR 玩家讀得到規則卻只看得到身邊。必須一邊講話一邊交換線索，在倒數結束前逃出密室、拆掉炸彈。改編自《Keep Talking and Nobody Explodes》，重點放在原作沒有的虛實互動。

| | |
|---|---|
| Demo 影片 | TODO：YouTube 連結 ／ [docs/demo.mp4](docs/demo.mp4) |
| 期末簡報 | TODO：[docs/slides.pdf](docs/slides.pdf) |
| 定稿報告 | [docs/final-report.pdf](docs/final-report.pdf)（11/26，原始稿 [docs/final-report.md](docs/final-report.md)） |
| 提案報告 | [docs/proposal.pdf](docs/proposal.pdf) |

---

## 目錄

- [Cross Defuse：虛實同步拆彈](#cross-defuse虛實同步拆彈)
  - [目錄](#目錄)
  - [一局怎麼玩](#一局怎麼玩)
  - [系統架構](#系統架構)
  - [目前進度](#目前進度)
  - [硬體](#硬體)
  - [軟體環境](#軟體環境)
  - [安裝與執行](#安裝與執行)
    - [0. 取得專案](#0-取得專案)
    - [1. 接線](#1-接線)
    - [2. 燒錄 Arduino](#2-燒錄-arduino)
    - [3. 燒錄 MAX78000（選做）](#3-燒錄-max78000選做)
    - [4. 啟動樹莓派伺服器](#4-啟動樹莓派伺服器)
    - [5. 啟動 VR 端](#5-啟動-vr-端)
    - [6. 開始一局](#6-開始一局)
  - [測試](#測試)
  - [專案結構](#專案結構)
  - [分支與工作流程](#分支與工作流程)
  - [成員分工](#成員分工)
  - [疑難排解](#疑難排解)
  - [AI 使用說明](#ai-使用說明)
  - [參考資料](#參考資料)

---

## 一局怎麼玩

```mermaid
flowchart LR
    IDLE -->|Unity 送 START| EXPLORE
    EXPLORE -->|按鈕、摩斯碼都解完<br/>且平台停在出口 E| SYNC
    SYNC -->|兩根指針一起對準| DEFUSE
    DEFUSE -->|拔對線| UNLOCK
    UNLOCK -->|VR 拉下拉桿| FINAL
    FINAL -->|鑰匙轉到 ON| OVER
    DEFUSE -.->|結尾關掉時<br/>拔對線直接獲勝| OVER
```

| 關卡 | 實體玩家看到 | VR 玩家看到 | 怎麼合作 |
|---|---|---|---|
| 密室探索（`EXPLORE`） | 點矩陣：平台、尖刺球、線索、出口的位置 | 身邊的尖刺球、牆上的線索 | 實體報位置、用方向鈕移動平台；VR 報危險、閃開尖刺球，走到線索旁讀規則 |
| ① 按鈕 | LCD 上的序號、燈條顏色、倒數 | 牆上線索 1：短按或長按、燈色對應的數字 | 實體報序號和燈色 → VR 查表 → 實體照指示按下、放開 |
| ② 摩斯碼 | LED 閃的摩斯碼、LCD 上的頻率 | 牆上線索 2：摩斯對照表、單字頻率表 | 實體念長短 → VR 解出單字、查頻率 → 實體轉旋鈕、按送出 |
| 同步鎖（`SYNC`） | SG90 指針、LCD 上的拉桿目標 | 門鎖指針、門上的旋鈕目標 | 實體旋鈕控制 VR 門鎖指針，VR 拉桿控制實體指針，兩根要一起對準 1.5 秒 |
| 拔線（`DEFUSE`） | LCD 上的序號、5 條線 | 出口房間的拔線表 | 實體報序號 → VR 查顏色 → 實體拔線 |
| 結尾（`UNLOCK`→`FINAL`，可關掉） | 炸彈的小門打開，裡面有鑰匙 | 面前解鎖的拉桿 | VR 拉下拉桿 → 小門打開 → 實體拿出鑰匙插進面板、轉到 ON |

- 倒數 5 分鐘（`game.time_limit_sec`），兩人共用。失誤滿 3 次、倒數歸零或拔錯線就爆炸。
- 被尖刺球撞到、按鈕或摩斯碼答錯都算一次失誤；失誤時蜂鳴器響、失誤燈亮一顆。
- 地圖、序號、燈色、摩斯單字、同步鎖目標每局由樹莓派隨機產生，所以每局答案都不同。
- 摩斯碼和結尾在開發期間先關掉（`features.morse`、`features.finale`），做好再打開。
- **每局結束**：鑰匙轉回 OFF、放回小門，拔掉的線插回去，再在 Unity 按「重設」或「再玩一局」。
- 完整規則見 [manuals/puzzle-rules.md](manuals/puzzle-rules.md)。

## 系統架構

```mermaid
flowchart LR
    Q["Meta Quest 3S<br/>VR 玩家"] <-->|Quest Link| PC["PC<br/>Unity"]
    PC <-->|"Wi-Fi UDP<br/>樹莓派收 5005／PC 收 5006"| RPi["Raspberry Pi 4<br/>遊戲伺服器（Python）"]
    RPi <-->|"USB Serial 115200"| ARD["Arduino Mega 2560<br/>實體炸彈"]
    RPi <-.->|"USB Serial（選做）"| MAX["MAX78000<br/>語音控制平台"]
```

| 元件 | 角色 |
|---|---|
| PC＋Unity | VR 密室場景，經 Quest Link 串流到頭盔；判斷尖刺球有沒有撞到 VR 玩家、VR 拉桿有沒有拉下 |
| Raspberry Pi 4 | 遊戲伺服器、**唯一的狀態來源**：倒數、失誤、隨機地圖與題目、平台位置、目前階段；判斷同步鎖；轉發各端訊息。不接任何 GPIO 元件 |
| Arduino Mega 2560 | 面板上的所有元件：點矩陣、TM1637 倒數、LCD、失誤燈、方向鈕、大按鈕＋燈條、摩斯碼、旋鈕、兩顆伺服馬達、拔線、鑰匙開關、蜂鳴器；判斷按鈕、摩斯碼、拔線、鑰匙 |
| MAX78000（選做） | 語音辨識 up／down／left／right，效果和方向鈕一樣 |

- 樹莓派、Mega 和行動電源都裝在炸彈盒裡，實體炸彈不用接 PC，可以拿在手上。
- 樹莓派出題、看得到結果的那一端判題，用 `SOLVED`／`FAIL` 回報；階段由樹莓派用 `STAGE` 明確送出。
- 各端之間的所有指令定義在 [protocol/PROTOCOL.md](protocol/PROTOCOL.md)（v0.4）。

## 目前進度

| 端 | 已完成（已合併進 `dev`） | 還沒做 |
|---|---|---|
| 通訊協定 | v0.4 定案（PR #14） | 試玩後調數值 |
| Arduino | ① 韌體骨架（PR #8）、② 倒數／LCD／失誤燈／蜂鳴器（PR #12）、③ 方向鈕＋點矩陣（PR #18）、⑤ 按鈕：常閉大按鈕＋RGB 燈條、TAP／HOLD 判題（PR #26），都在 Mega 上實機測過、接伺服器跑過端到端 | ④ 同步鎖 → ⑥ 拔線 → ⑦ 全部模組一起接 → ⑧ 結尾 → ⑨ 摩斯碼 |
| 樹莓派 | ① 伺服器骨架（PR #10）、② 遊戲迴圈：倒數、`STATE`、失誤、`GAME_OVER`（PR #11）；實機部署（PR #17）；協定 v0.4：Unity 送 `START`／`RESET`、尖刺球冷卻、`features.finale`（PR #22）；③ 地圖與平台：隨機地圖、`MAP`／`POS`、方向鈕移動平台（PR #23）；出題：開局送 `CFG`、按鈕解開＋平台停在出口才進 `SYNC`（PR #25）；④ 同步鎖：`POT`／`LEVER` 轉送、對準 1.5 秒 → `DEFUSE`（PR #27） | ⑤ 拔線、結尾、勝利 → ⑥ 開機自動啟動 |
| 硬體 | 零件表、供電、接線表（PR #19）；RGB 燈條改共陽（PR #26） | 炸彈盒：量尺寸重畫開孔 → 紙板版 → 正式版 |
| VR | Unity 專案建立、接收 `STATE` 同步倒數（PR #20）；桌面版 Start／Reset 面板：送 `START`／`RESET`、等 `ACK` 逾時重送、重設前提示插回線和鑰匙（PR #29）；11/26 和 Quest 3S、樹莓派、Mega 實機聯測，倒數同步與開局／重設都正常（`v0.1`） | 接收 `MAP`／`POS`，建立 8×8 密室和移動平台 → 尖刺球碰撞、牆上線索與拔線表 → 同步鎖門的指針與拉桿、結尾拉桿 → 頭盔內用手把操作的開局／重設 → 完整通關 |

| 里程碑 | 日期 | 條件 |
|---|---|---|
| `v0.1` ✅ | 11/26 | 端到端打通：開局握手 → 倒數 → 實體 TM1637 和 VR 同步顯示秒數（11/26 實機聯測完成） |
| `v0.5` | 12/3 | 判斷點：關掉摩斯碼和結尾，一局能從頭玩到尾，點矩陣／同步鎖／按鈕／拔線在實體硬體上可解，連玩 3 局不斷線 |
| `v0.9` | 12/13 | 整合測試完成、demo 影片 |
| `v1.0-submission` | 12/14 18:00 前 | 繳交版本 |

## 硬體

完整零件表、供電圖和接線表見 [hardware/README.md](hardware/README.md)；炸彈盒見 [hardware/enclosure/README.md](hardware/enclosure/README.md)。

- PC（Windows，可執行 Meta Quest Link）、Meta Quest 3S＋Link 線
- Raspberry Pi 4 Model B（4 GB）＋microSD
- Arduino Mega 2560
- 面板元件：MAX7219 8×8 點矩陣、TM1637 四位數七段顯示器、16×2 I²C LCD、22 mm 電玩按鈕 ×5、φ25 蘑菇頭按鈕（常閉）、RGB LED（共陽）、可變電阻 ×2、SG90、MG90S、鑰匙開關、LED ×4（失誤燈 3＋摩斯 1）、無源蜂鳴器、5 條拔線
- 行動電源（5V 雙口，其中一口能給 3 A）
- MAX78000FTHR（選做）

腳位以 [arduino/bomb_firmware/pins.h](arduino/bomb_firmware/pins.h) 為準：Mega 尾端雙排針每個模組排在同一排、連續的位置，可以用單排排線一次插好。

## 軟體環境

| 項目 | 版本 |
|---|---|
| Unity | 6000.6.0f1（`unity/CrossDefuseVR/ProjectSettings/ProjectVersion.txt`） |
| VR SDK | XR Interaction Toolkit 3.6.0、OpenXR 1.18.0、Meta OpenXR 2.6.1（`unity/CrossDefuseVR/Packages/manifest.json`） |
| Meta Horizon Link（PC 端） | 1.115.0（Settings → General → OpenXR Runtime 設成 Meta Horizon Link） |
| Raspberry Pi OS | 課程映像 2026-09-15（Debian 13 Trixie，64-bit） |
| Python | 3.10 以上（樹莓派上是 3.13.5）；套件見 `rpi-server/requirements.txt` |
| Arduino IDE | 2.3.10；library 和版本見 [arduino/README.md](arduino/README.md) |
| MAXIM MSDK（選做） | TODO（見 [max78000/README.md](max78000/README.md)） |

## 安裝與執行

### 0. 取得專案

```bash
git clone https://github.com/ShadowEE13/cross-defuse.git
cd cross-defuse
git checkout v1.0-submission   # 繳交版本（開發中的版本在 dev）
```

### 1. 接線

照 [hardware/README.md](hardware/README.md) 的接線表接好實體炸彈。兩顆伺服馬達、點矩陣和 TM1637 吃行動電源的電源軌，**電源軌的 5V 不接 Mega 的 5V**，GND 只用一條線接到 Mega。最後用 USB 線把 Mega（和選做的 MAX78000）接到樹莓派。

### 2. 燒錄 Arduino

照 [arduino/README.md](arduino/README.md)：裝好 library，用 Arduino IDE 開 `arduino/bomb_firmware/bomb_firmware.ino`，Board 選 Arduino Mega or Mega 2560，Upload。燒完可以先用 Serial Monitor（115200、Newline）手打指令測試，不用接樹莓派。

### 3. 燒錄 MAX78000（選做）

見 [max78000/README.md](max78000/README.md)。沒有用 MAX78000 時跳過，`config.yaml` 的 `serial.max78000.enabled` 維持 `false`。

### 4. 啟動樹莓派伺服器

網路、傳檔和第一次安裝的完整步驟見 [rpi-server/README.md](rpi-server/README.md)。重點：

- PC 和樹莓派連同一個手機熱點；樹莓派在 iPhone 熱點上固定是 `172.20.10.14`（SSH 也可以用 `rpi-01.local`，但 Unity 目前只能填 IP）。
- Windows 要把熱點的網路設定檔設成**私人網路**，不然防火牆會擋掉樹莓派送給 PC 的 UDP。

```bash
cd ~/cross-defuse/rpi-server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml   # 把 serial.arduino.port 改成 ls /dev/serial/by-id/ 查到的路徑
python server.py
```

Mega 和 Unity 都連上時，終端機會印出：

```
INFO    io     arduino 握手完成
INFO    game   Arduino 已連上
INFO    io     pc 位址設為 172.20.10.x:5006
INFO    game   PC 已連上
```

**不接硬體也能跑**：伺服器只用 Python、不碰 GPIO，可以直接在 PC 上執行，用 `tools/fake_arduino.py`、`tools/fake_unity.py` 代替 Arduino 和 Unity（見 [rpi-server/README.md](rpi-server/README.md)「在 PC（Windows）上執行」）。

### 5. 啟動 VR 端

詳見 [unity/README.md](unity/README.md)。

1. Unity Hub → **Add project from disk** → 選 `unity/CrossDefuseVR/`（Unity 6000.6.0f1）。
2. 開啟 `Assets/_Project/Scenes/Main.unity`。
3. 在 `CountdownText` 的 **Server Countdown → Server Address** 填樹莓派 IP：`172.20.10.14`（伺服器在同一台 PC 上時填 `127.0.0.1`）。只能填 IPv4 位址，不能填 `rpi-01.local`。
4. 頭盔連上 PC（Air Link）：
    1. PC 開啟 **Meta Horizon Link** 並登入，確認 **Settings → General → OpenXR Runtime** 是 Meta Horizon Link；**Project Settings → XR Plug-in Management** 的桌面（Windows／Standalone）分頁已勾選 **OpenXR**。
    2. PC 和頭盔連同一個網路（要連得到樹莓派，所以 demo 時是同一個手機熱點；畫面卡頓時改用 Link 線）。
    3. 戴上頭盔，按右手把的 **Meta 鍵** → 狀態列開啟快速設定 → **Link** → 打開 **Use Air Link** → 選這台 PC。
    4. 第一次連線按 **Pair**，核對頭盔和 PC 上的配對碼，在 PC 按 **Confirm**，再回頭盔按 **Launch**；看到 Link 的介面就是連上了。
5. 先啟動伺服器，再按 **Play**。等待 `STATE` 時畫面顯示 `--:--`，連上後顯示 `05:00`；轉頭時視角會跟著動。

### 6. 開始一局

1. 確認 LCD 第 1 行是 `CROSS DEFUSE`（`IDLE`），5 條線都插著、鑰匙在 OFF 並放在小門裡。
2. 在 Unity 的 Start／Reset 面板按 **Start**：Unity 送 `START`，樹莓派開局，TM1637 和 VR 一起從 05:00 往下數。
3. 結束後照[一局怎麼玩](#一局怎麼玩)的「每局結束」把鑰匙和線放回去，再按 **Reset** 或 **Start**（進過拔線階段的局，Unity 會先跳出提示，確認線和鑰匙都放回去才送出）。

> 測試時也可以不用 Unity 開局：伺服器加 `--debug`，用 `fake_unity.py --remote` 當遙控器打 `start`／`reset`（見 [rpi-server/README.md](rpi-server/README.md)「開局」）。熱點上不要開不加 `--remote` 的 `fake_unity.py`，它會跟 Unity 搶連線。

## 測試

| 對象 | 怎麼測 | 需要硬體嗎 |
|---|---|---|
| 樹莓派伺服器 | `cd rpi-server && python -m pytest`（遊戲邏輯、地圖生成、出題、同步鎖、連線、亂碼、整局流程） | 不用 |
| Arduino 韌體 | `bash arduino/tests/run.sh`（g++ 編 Mega、Uno 腳位各一次，Linux／WSL／MSYS2） | 不用 |
| Arduino 接線 | Wokwi 模擬（[arduino/wokwi/README.md](arduino/wokwi/README.md)） | 不用 |
| Arduino 實機 | Serial Monitor 手打指令；`arduino/tools/serial_burst.py` 壓力測試（看 `loopmax_us` 要在 5000 以內） | Mega |
| 端到端 | 樹莓派＋Mega＋Unity（或 `fake_unity.py`）跑一整局 | 全部 |

## 專案結構

```
cross-defuse/
├── README.md
├── CONTRIBUTING.md            Git 協作流程與規範
├── protocol/PROTOCOL.md       通訊協定（所有指令）
├── manuals/puzzle-rules.md    謎題規則（燈色、摩斯單字、拔線表）
├── unity/                     VR 端（Unity 專案）
├── rpi-server/                樹莓派遊戲伺服器（Python）、假 Arduino／假 Unity、pytest
├── arduino/
│   ├── bomb_firmware/         實體炸彈韌體（腳位在 pins.h、模組開關在 config.h）
│   ├── tests/                 電腦上跑的測試
│   ├── tools/                 實機壓力測試
│   └── wokwi/                 Wokwi 模擬接線
├── hardware/                  零件表、供電、接線表；enclosure/ 炸彈盒
├── max78000/                  語音控制平台（選做）
├── docs/                      報告、簡報、demo 影片、開發日誌、繳交檢查清單
└── .github/                   PR 模板、Discord 通知
```

## 分支與工作流程

完整規則見 [CONTRIBUTING.md](CONTRIBUTING.md)。

```
main          穩定版本；只在里程碑時從 dev 合併並打標籤
 └ dev        整合分支；平常所有 PR 的目標
    ├ feature/…   新模組、新功能
    ├ fix/…       修 bug
    └ docs/…      只改文件
```

- 所有修改都走 Pull Request、base 選 `dev`，用 Create a merge commit 合併，合併後不刪分支。
- 只動自己負責的資料夾可以自己合併；動到共用檔案（協定、手冊、README、`docs/` 等）或對方的資料夾要對方 Approve。`dev` → `main` 要兩人都實際跑過、對方 Approve。
- commit 格式：`<類型>(<範圍>): <說明>`，例如 `feat(arduino): 方向鈕與點矩陣`。類型 `feat`／`fix`／`docs`／`refactor`／`test`／`chore`，範圍 `vr`／`rpi`／`arduino`／`max`／`protocol`／`hw`／`docs`。

| 分支 | 內容 | 狀態 |
|---|---|---|
| `feature/hw-firmware-base` | Arduino ① 韌體骨架、指令解析、Wokwi | 已合併（PR #8） |
| `feature/hw-countdown` | Arduino ② TM1637 倒數、蜂鳴器、LCD、失誤燈 | 已合併（PR #12） |
| `feature/hw-dpad-matrix` | Arduino ③ 方向鈕、點矩陣、單排排線腳位 | 已合併（PR #18） |
| `feature/hw-button` | Arduino ⑤ 按鈕（常閉大按鈕＋RGB 燈條、TAP／HOLD 判題） | 已合併（PR #26） |
| `feature/hw-sync`、`hw-wires`、`hw-mega`、`hw-finale`、`hw-morse` | Arduino ④、⑥–⑨ | 預計 |
| `feature/hw-enclosure` | 零件表、供電、接線表、炸彈盒 | 進行中（PR #9、#13、#16、#19 已合併） |
| `feature/rpi-server-base` | 樹莓派 ① 伺服器骨架、握手、假 Arduino／假 Unity | 已合併（PR #10） |
| `feature/rpi-game-loop` | 樹莓派 ② 倒數、`STATE`、失誤、`GAME_OVER` | 已合併（PR #11） |
| `feature/rpi-protocol-v0.4` | 樹莓派改成協定 v0.4 | 已合併（PR #22） |
| `feature/rpi-map-platform` | 樹莓派 ③ 隨機地圖（mapgen）、`MAP`／`POS`、平台移動 | 已合併（PR #23） |
| `feature/rpi-puzzles` | 樹莓派出題（`CFG,SERIAL`／`BUTTON`／`SYNC`／`WIRES`）、進 `SYNC` 的條件 | 已合併（PR #25） |
| `feature/rpi-sync` | 樹莓派 ④ 同步鎖：`POT`／`LEVER` 轉送與判定 | 已合併（PR #27） |
| `feature/rpi-stages`、`rpi-deploy` | 樹莓派 ⑤ 拔線、結尾、勝利，⑥ 開機自動啟動 | 預計 |
| `feature/rpi-kws` | MAX78000 語音控制平台（選做） | 預計 |
| `feature/unity-setup` | Unity 專案建立、接收 `STATE` 同步倒數 | 已合併（PR #20） |
| `feature/vr-start-reset` | Unity 桌面版 Start／Reset 面板（`START`／`RESET`、逾時重送、重設前提示） | 已合併（PR #29） |
| `feature/vr-…` | VR 端之後的功能（密室與平台、尖刺球、線索、同步鎖門與拉桿、拔線表、結尾拉桿） | 預計 |
| `feature/discord-notify` | GitHub 動態通知到 Discord | 已合併（PR #3） |
| `docs/…` | 協定（`docs/protocol-v0.3`、`docs/protocol-v0.4`）、合併規則、開發日誌（`docs/dev-log`，每週日合併一次）、定稿報告等 | — |

## 成員分工

| 成員 | 學號 | 負責項目 |
|---|---|---|
| 江翰霖 | 113511221 | VR 端：Unity 密室場景、平台與尖刺球、牆上線索、同步鎖門鎖與拉桿、拔線表、出口拉桿、PC 端 UDP 通訊 |
| 馮奕勛 | 113511108 | 實體端：Arduino 韌體、樹莓派遊戲伺服器、硬體與炸彈盒、MAX78000（選做）、repo 管理 |
| 共同 | — | 玩法與謎題規則、通訊協定、整合測試、報告、簡報、demo 影片 |

## 疑難排解

| 症狀 | 可能原因 | 解法 |
|---|---|---|
| Unity 收不到樹莓派的訊息，但樹莓派 log 有 `pc 位址設為 …:5006` | Windows 把熱點當成公用網路，防火牆擋 UDP | 熱點的網路設定檔改成私人網路；防火牆詢問時允許 Unity／Python 使用私人網路 |
| PC 和樹莓派 ping 不到 | 不在同一個網路，或校園 Wi-Fi 隔離裝置 | 兩邊連同一個手機熱點；`ping -4 172.20.10.14` |
| 樹莓派找不到 Arduino | 序列埠路徑不對 | `ls /dev/serial/by-id/` 查詢後更新 `config.yaml` |
| 序列埠 Permission denied | 帳號不在 `dialout` 群組 | `sudo usermod -aG dialout $USER`，登出再登入 |
| 遊戲中整顆炸彈卡住、畫面停住 | Mega 重開機後卡在開機程式（樹莓派一直送資料） | 重開伺服器（重新開埠會等 Mega 開機完）；處理方式還在定 |
| 點矩陣全亮或完全不亮 | 接觸不良（MAX7219 收不到指令時會停在全亮） | 插緊或焊好點矩陣的線，按 Mega 的 RESET |
| 蜂鳴器一直嗡嗡叫 | TM1637、點矩陣的電流讓共用的 GND 起伏 | 蜂鳴器的 GND 單獨拉一條線回 Mega（見 hardware/README「供電」） |
| 樹莓派不穩、自己重開 | 供電不足 | `vcgencmd get_throttled` 要是 `throttled=0x0`；行動電源那一口要能給 5V 3A |
| 開 Unity 專案跳出升級提示 | Unity 版本不同 | 安裝「軟體環境」指定的版本 |
| 場景出現 Missing Script／Missing Prefab | `.meta` 檔缺失 | 用 `git clone` 取得完整專案 |

## AI 使用說明

| 用途 | 工具 |
|---|---|
| 輔助整理課程規定、發想玩法與謎題、撰寫提案與定稿報告初稿 | Claude（Anthropic） |
| 產生提案與定稿報告的預期完成示意圖 | Canva AI 圖像生成 |
| 輔助規劃 repo 結構、Git 協作流程、通訊協定與文件 | Claude（Anthropic） |
| 輔助撰寫 Arduino 韌體、樹莓派伺服器、測試程式的初稿與除錯 | Claude（Anthropic） |
| 輔助撰寫 Unity 的 Start／Reset 面板與 UDP 指令收送、確認回覆與逾時重送，並用本機伺服器和假 Arduino 驗證開局、重設與倒數（PR #29） | OpenAI Codex |
| 輔助審查 Unity 的 PR（UDP 收包、Wi-Fi 斷線後重連、封包行尾 `\r`、協定對照） | Claude（Anthropic） |

AI 產出的程式和文件都經組員閱讀、修改，並在實機或測試中跑過後才合併。

## 參考資料

- Steel Crate Games, *Keep Talking and Nobody Explodes*
- Analog Devices, MSDK：MAX78000 `kws20_demo` 範例
- 課程講義：MechaXRLab2026 Lecture 1–6、Raspberry Pi Lab 1–3、MAX78000 教材
- Library：TM1637（Avishay Orpaz）、LiquidCrystal I2C（Frank de Brabander）、LedControl（Eberhard Fahle）、pyserial、PyYAML
