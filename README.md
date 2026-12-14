# Cross Defuse：虛實同步拆彈

> 國立陽明交通大學 電機工程學系｜機電整合與延展實境實驗（Mechatronics and XR Lab）2026 期末專題

兩位玩家在同一個房間合作拆一顆炸彈。VR 玩家戴著 Meta Quest 3S，站在一座會移動的平台上，困在 8×8 的格子密室裡，地板是密密麻麻的雷射線、往下是深淵，只有平台是安全的；實體玩家面前是一台 Arduino 實體炸彈，面板上的點矩陣顯示整張地圖，方向鈕控制 VR 玩家腳下的平台。兩人只看得到一半的資訊：實體玩家看得到整張地圖、知道線索在哪一格，卻讀不到規則；VR 玩家只看得到平台周圍 5×5 格內的尖刺球，要讓平台停在線索格上才讀得到規則，也看不到炸彈面板上的序號和燈色。必須一邊講話一邊交換線索：把平台開到出口、兩人一起解開門上的同步鎖，VR 玩家走進第 2 個房間讀拔線表，最後打開籠子拉下出口拉桿、實體玩家轉動拆彈鑰匙，在倒數結束前逃出密室、拆掉炸彈。改編自《Keep Talking and Nobody Explodes》，重點放在原作沒有的虛實互動。

| | |
|---|---|
| Demo 影片 | [docs/demo-escape-room.mp4](docs/demo-escape-room.mp4)：密室版完整一局（12/14，Quest 3S 頭盔畫面，單人切換透視操作實體炸彈盒，2 分 12 秒）<br>[docs/demo.mp4](docs/demo.mp4)：12/10 舊場景版（左：實體炸彈盒，右：VR 頭盔畫面，同一局）<br>[docs/pi-boot.mp4](docs/pi-boot.mp4)：插電開機，約 2 分鐘倒數顯示 05:00 就能開局 |
| 期末簡報 | [docs/slides.pdf](docs/slides.pdf) |
| 測試紀錄 | [docs/test-log.md](docs/test-log.md) |
| 定稿報告 | [docs/final-report.pdf](docs/final-report.pdf)（11/26，原始稿 [docs/final-report.md](docs/final-report.md)；之後的設計改變寫在這份 README 和簡報） |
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
    - [3. 啟動樹莓派伺服器](#3-啟動樹莓派伺服器)
    - [4. 啟動 VR 端](#4-啟動-vr-端)
    - [5. 開始一局](#5-開始一局)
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
    EXPLORE -->|按鈕解開<br/>且平台停在出口 E| SYNC
    SYNC -->|兩根指針一起對準 1.5 秒| DEFUSE
    DEFUSE -->|拔對線| UNLOCK
    UNLOCK -->|VR 拉下出口拉桿| FINAL
    FINAL -->|鑰匙轉到 ON| OVER
```

| 關卡 | 實體玩家看到 | VR 玩家看到 | 怎麼合作 |
|---|---|---|---|
| 密室探索（`EXPLORE`） | 點矩陣：平台（恆亮）、尖刺球（慢閃）、線索（快閃）、出口（雙閃） | 密室的格子、出口，和平台周圍 5×5 格內的尖刺球；看不到線索在哪一格，平台停在線索格上才出現規則牌 | 實體報位置、用方向鈕移動平台；VR 報危險、閃開尖刺球；實體把平台開到線索格上，VR 讀規則 |
| 按鈕 | LCD 上的序號、大按鈕旁 RGB LED 的顏色、倒數 | 牆上線索 1：短按或長按、燈色對應的數字 | 實體報序號和燈色 → VR 查表 → 實體照指示按下、放開 |
| 同步鎖（`SYNC`） | SG90 指針和刻度、LCD 上的拉桿目標 | 出口門旁牆上的 0–9 刻度盤：門鎖指針、旋鈕目標；牆上控制台的拉桿 | 實體旋鈕控制 VR 門上的指針，VR 拉桿控制實體 SG90 指針；互相報數，兩根一起對準 1.5 秒 |
| 拔線（`DEFUSE`） | LCD 上的序號、5 條線 | 出口門自動滑開，走進第 2 個房間，後牆上的拔線表；出口拉桿鎖在旁邊的籠子裡 | 實體報序號 → VR 查顏色 → 實體拔線 |
| 結尾（`UNLOCK`→`FINAL`） | LCD `LEVER UNLOCKED` → 鑰匙盒的小門解鎖 | 籠子打開，裡面的出口拉桿解鎖；拆彈成功時房間 2 的後牆打開、外面透進光，可以走出去 | VR 把拉桿往自己拉下 → 鑰匙盒解鎖 → 實體掀開小門拿出鑰匙，插進主面板轉到 ON |

- 倒數 5 分鐘（`game.time_limit_sec`），兩人共用。失誤滿 3 次、倒數歸零或拔錯線就爆炸。
- 失誤：被尖刺球撞到、探索時掉出平台（Unity 判斷，傳回平台中央）、按鈕按錯。失誤時蜂鳴器響、失誤燈亮一顆，VR 視野外圈泛紅、手把震動。
- 地圖、序號、燈色、同步鎖目標、要拔的線每局由樹莓派隨機產生，每局答案都不同。
- 蜂鳴器會提示：開局、按鈕解開、進同步鎖、兩邊都對準時的滴聲、拔線、失誤、倒數越到後面越急、爆炸。VR 端也有對應的音效（開門、解鎖、平台移動、失誤、爆炸、成功，最後 30 秒有心跳聲）。
- **Demo 設定**：`rpi-server/config.example.yaml` 是 `features.morse: false`、`features.finale: true`。`finale` 改成 `false` 時沒有結尾，拔對線直接獲勝。
- **每局結束**：鑰匙轉回 OFF、放回鑰匙盒並把小門關好，拔掉的線插回去，再在 Unity 按「Reset」或「Start」（Unity 會先跳出提示確認）。
- 完整規則見 [manuals/puzzle-rules.md](manuals/puzzle-rules.md)。
- **沒有實作**：摩斯碼模組、MAX78000 語音控制平台（12/8 為了在期限內把核心玩法和結尾做穩而砍掉，見[目前進度](#目前進度)的「未來工作」）。規則和協定裡關於摩斯碼的部分保留當設計紀錄。

## 系統架構

```mermaid
flowchart LR
    Q["Meta Quest 3S<br/>VR 玩家（Unity 單機 APK）"] <-->|"Wi-Fi UDP（手機熱點）<br/>樹莓派收 5005／VR 收 5006"| RPi["Raspberry Pi 4<br/>遊戲伺服器（Python）"]
    RPi <-->|"USB Serial 115200"| ARD["Arduino Mega 2560<br/>實體炸彈"]
```

| 元件 | 角色 |
|---|---|
| Quest 3S＋Unity | VR 密室場景；demo 用單機 APK 直接在頭盔上跑、自動連 `172.20.10.14`（開發時也可以在 PC 上 Play、經 Quest Link 串流）；判斷尖刺球有沒有撞到 VR 玩家、有沒有掉出平台、出口拉桿有沒有拉下 |
| Raspberry Pi 4 | 遊戲伺服器、**唯一的狀態來源**：倒數、失誤、隨機地圖與題目、平台位置、目前階段；判斷同步鎖；轉發各端訊息。不接任何 GPIO 元件；開機自動啟動（systemd） |
| Arduino Mega 2560 | 面板上的所有元件：點矩陣、TM1637 倒數、LCD、失誤燈、方向鈕、大按鈕＋RGB LED、同步鎖旋鈕與 SG90 指針、拔線、鑰匙盒門鎖（MG90S）、鑰匙開關、蜂鳴器；判斷按鈕、拔線、鑰匙 |

- 炸彈做成**模組化**：3D 列印的格子底板上，用銅柱架起各模組的面板（主面板、地圖、按鈕、同步鎖、鑰匙盒）；樹莓派和 Mega 鎖在主面板下方的電子托盤，行動電源放在底板外面。
- 樹莓派出題、看得到結果的那一端判題，用 `SOLVED`／`FAIL` 回報；階段由樹莓派用 `STAGE` 明確送出。
- 各端之間的所有指令定義在 [protocol/PROTOCOL.md](protocol/PROTOCOL.md)（v0.5）。

## 目前進度

全部功能都已合併進 `dev`，並在實機上測過（數字見 [docs/test-log.md](docs/test-log.md)）。

| 端 | 完成內容（PR） |
|---|---|
| 通訊協定 | v0.3 新玩法（#7）→ v0.4 尖刺球常駐、結尾開關、Unity 開局與重設（#14）→ v0.5 Arduino 卡在開機程式的偵測與恢復（#35） |
| Arduino | ① 韌體骨架、指令解析、Wokwi（#8）② 倒數、LCD、失誤燈、蜂鳴器（#12）③ 方向鈕＋點矩陣（#18）⑤ 按鈕：常閉大按鈕＋RGB、短按／長按判題（#26）④ 同步鎖：旋鈕、SG90 指針（#32）⑥ 拔線（#34）⑦ 全部模組接在 Mega 上、壓低 `loop()` 時間（#37）⑧ 結尾（鑰匙盒門鎖、拆彈鑰匙）、提示音、伺服馬達限速、已解線索不亮（#44）繳交前整理（#48）同步鎖指針方向對調（#56） |
| 樹莓派 | ① 伺服器骨架、握手（#10）② 倒數、`STATE`、失誤、`GAME_OVER`（#11）協定 v0.4（#22）③ 隨機地圖與平台（#23）出題、進同步鎖的條件（#25）④ 同步鎖判定（#27）⑤ 拔線、結尾、勝利（#33）v0.5 探測（#36）⑥ systemd 開機自動啟動（#38）開機等待與預設值修正（#47）繳交前整理（#50） |
| VR | Unity 專案、同步倒數（#20）開局／重設面板（#29）地圖、載人平台、同步鎖（#41）尖刺球、牆上線索、拔線表、3D 拉桿、結果面板（#42）出口拉桿、門上的同步鎖刻度與指針（#45）回到待機時平台回起點（#46）第一次開專案不跳範本歡迎視窗（#51、#52）出口拉桿從抓住那一刻開始算（#54）按鈕牌提醒問燈色（#55）`unity/README` 重寫（#53）Quest 單機操作、頭盔內面板、拉桿底座（組員 12/10 直接推上 dev）頭盔面板與倒數移到視野下緣、斷線時倒數 `--:--`（#57）只看得到周圍 5×5 的尖刺球（#58）拉桿位置調整、拔線時收起拉桿（#59）夜空、霧、深淵與金屬材質（#60）音效與手把震動（#61）密室場景：雷射地板、牆上同步鎖、出口門、第 2 個房間與籠子裡的出口拉桿（#62）逃脫成功演出、結果牌顯示剩餘時間與失誤（#63） |
| 硬體 | 零件表、供電、接線表（#9、#13、#16、#19、#40）；模組化炸彈盒（3D 列印）、外殼產生腳本與 STL、實際接線與照片、試裝結果（#64） |

| 里程碑 | 日期 | 條件 |
|---|---|---|
| `v0.1` ✅ | 11/26 | 端到端打通：開局握手 → 倒數 → 實體 TM1637 和 VR 同步顯示秒數 |
| `v0.5` ✅ | 12/3（tag 12/8） | 一局能從頭玩到尾，點矩陣／同步鎖／按鈕／拔線在實體硬體上可解，連玩 3 局不斷線 |
| `v0.9` | 12/10–12/14 | 炸彈盒＋Quest 實機整局（含結尾）、demo 影片（併入 `v1.0-submission`，沒有另外打標籤） |
| `v1.0-submission` | 12/14 18:00 前 | 繳交版本 |

**未來工作**（沒有實作）：

- 摩斯碼模組：LED 閃單字、旋鈕選頻率（規則見 `manuals/puzzle-rules.md`，協定裡的 `CFG,MORSE`、`MORSE` 位元保留）。
- MAX78000 語音控制平台：說 up／down／left／right 移動平台（協定的 `KW`，見 [max78000/README.md](max78000/README.md)）。
- 會移動的尖刺球、更多陷阱種類（雷射地板目前只是畫面，不會判定）。
- VR 介面改成繁體中文（要另外加中文字型）。

## 硬體

完整零件表、供電圖和接線表見 [hardware/README.md](hardware/README.md)；炸彈盒見 [hardware/enclosure/README.md](hardware/enclosure/README.md)。

- PC（Windows，可執行 Meta Horizon Link）、Meta Quest 3S
- Raspberry Pi 4 Model B（4 GB）＋microSD
- Arduino Mega 2560
- 面板元件：MAX7219 8×8 點矩陣、TM1637 四位數七段顯示器、16×2 I²C LCD、5111 電玩按鈕 ×4（方向鈕，28 mm 開孔）、22 mm 紅色蘑菇頭按鈕（常閉）、10 mm RGB LED（共陽）、可變電阻（同步鎖旋鈕）、SG90（同步鎖指針）、MG90S（鑰匙盒門鎖）、22 mm 鑰匙開關、紅色 LED ×3（失誤燈）、無源蜂鳴器、5 條拔線
- 行動電源：5V 雙口，A 口要能給 3 A（樹莓派），B 口給電源軌（伺服馬達、點矩陣、TM1637）
- 炸彈盒：3D 列印（底板 4 塊＋連接片、各模組面板、電子托盤、鑰匙盒）、M3 銅柱與螺絲

腳位以 [arduino/bomb_firmware/pins.h](arduino/bomb_firmware/pins.h) 為準：Mega 尾端雙排針每個模組排在同一排、連續的位置，可以用單排排線一次插好。

## 軟體環境

| 項目 | 版本 |
|---|---|
| Unity | 6000.6.0f1（`unity/CrossDefuseVR/ProjectSettings/ProjectVersion.txt`） |
| VR SDK | XR Interaction Toolkit 3.6.0、OpenXR 1.18.0、Meta OpenXR 2.6.1（`unity/CrossDefuseVR/Packages/manifest.json`） |
| Meta Horizon Link（PC 端） | 1.115.0（Settings → General → OpenXR Runtime 設成 Meta Horizon Link） |
| Raspberry Pi OS | 課程映像 2026-09-15（Debian 13 Trixie，64-bit） |
| Python | 3.10 以上（樹莓派上是 3.13.5）；套件見 `rpi-server/requirements.txt` |
| Arduino IDE | 2.3.10；Board package：Arduino AVR Boards 1.8.8；library 和版本見 [arduino/README.md](arduino/README.md) |

## 安裝與執行

### 0. 取得專案

```bash
git clone https://github.com/ShadowEE13/cross-defuse.git
cd cross-defuse
git checkout v1.0-submission   # 繳交版本
```

### 1. 接線

照 [hardware/README.md](hardware/README.md) 的接線表接好實體炸彈。兩顆伺服馬達、點矩陣和 TM1637 吃行動電源的電源軌，**電源軌的 5V 不接 Mega 的 5V**，GND 只用一條線接到 Mega。最後用 USB 線把 Mega 接到樹莓派。**先把線全部接好，最後才開行動電源**（開機順序見 hardware/README「供電」）。

### 2. 燒錄 Arduino

照 [arduino/README.md](arduino/README.md)：裝好 library，用 Arduino IDE 開 `arduino/bomb_firmware/bomb_firmware.ino`，Board 選 Arduino Mega or Mega 2560，Upload。燒完可以先用 Serial Monitor（115200、Newline）手打指令測試各模組，不用接樹莓派。

### 3. 啟動樹莓派伺服器

網路、傳檔、第一次安裝和開機自動啟動的完整步驟見 [rpi-server/README.md](rpi-server/README.md)。重點：

- PC 和樹莓派連同一個手機熱點；樹莓派在 iPhone 熱點上固定是 `172.20.10.14`（SSH 也可以用 `rpi-01.local`，但 Unity 只能填 IP）。
- Windows 要把熱點的網路設定檔設成**私人網路**，不然防火牆會擋掉樹莓派送給 PC 的 UDP。

```bash
cd ~/cross-defuse/rpi-server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml   # 範本就是 demo 設定；把 serial.arduino.port 改成 ls /dev/serial/by-id/ 查到的路徑
python server.py
```

Mega 和 Unity 都連上時，終端機會印出：

```
INFO    io     arduino 握手完成
INFO    game   Arduino 已連上
INFO    io     pc 位址設為 172.20.10.x:5006
INFO    game   PC 已連上
```

- **demo 時用開機自動啟動**：照 rpi-server/README「正式部署：開機自動啟動（systemd）」設定一次後，先開熱點、再接電，不用 SSH 就能玩。插電後約 2 分鐘，主面板倒數顯示 `05:00` 就能開局（[開機影片](docs/pi-boot.mp4)）。
- **不接硬體也能跑**：伺服器只用 Python、不碰 GPIO，可以直接在 PC 上執行，用 `tools/fake_arduino.py`、`tools/fake_unity.py` 代替 Arduino 和 Unity（見 rpi-server/README「在 PC（Windows）上執行」）。

### 4. 啟動 VR 端

詳見 [unity/README.md](unity/README.md)。

**demo 用 Quest 單機版（APK）**：程式在 Android 上自動連樹莓派的 `172.20.10.14`，不用改 Server Address、不用 PC。頭盔要先開啟開發者模式；用 USB 線接 PC，在 Unity 的 **File → Build Profiles** 選 **Android**（XR 設定專案裡已經做好）→ **Switch Platform** → **Build And Run** 裝進頭盔（頭盔上要允許 USB 偵錯）。之後頭盔連上同一個手機熱點，在頭盔的應用程式庫選「未知來源」，打開 CrossDefuseVR 就能玩，操作面板在頭盔裡（見下面第 6 點）。

以下是在 PC 上 Play、經 Quest Link 串流的方式（開發和測試用）：

1. Unity Hub → **Add project from disk** → 選 `unity/CrossDefuseVR/`（Unity 6000.6.0f1）。
2. 開啟 `Assets/_Project/Scenes/Main.unity`（**一定要開這個場景**；範本的 `Assets/Scenes/SampleScene.unity` 不是遊戲場景）。
3. 在 `CountdownText` 的 **Server Countdown → Server Address** 填樹莓派 IP：`172.20.10.14`（伺服器在同一台 PC 上時填 `127.0.0.1`）。只能填 IPv4 位址。
4. 頭盔連上 PC（Air Link）：
    1. PC 開啟 **Meta Horizon Link** 並登入，確認 **Settings → General → OpenXR Runtime** 是 Meta Horizon Link；**Project Settings → XR Plug-in Management** 的桌面（Windows／Standalone）分頁已勾選 **OpenXR**。
    2. PC 和頭盔連同一個網路（要連得到樹莓派，所以 demo 時是同一個手機熱點；畫面卡頓時改用 Link 線）。
    3. 戴上頭盔，按右手把的 **Meta 鍵** → 狀態列開啟快速設定 → **Link** → 打開 **Use Air Link** → 選這台 PC。
    4. 第一次連線按 **Pair**，核對頭盔和 PC 上的配對碼，在 PC 按 **Confirm**，再回頭盔按 **Launch**；看到 Link 的介面就是連上了。
5. 先啟動伺服器，再按 **Play**。等待 `STATE` 時畫面顯示 `--:--`，連上後顯示 `05:00`。
6. 頭盔裡也有操作面板：待機和結束時顯示 **Start**／**Reset**，遊戲中縮成一行放在視野下緣，顯示目前階段和失誤次數（倒數也在下緣中間；跟伺服器斷線超過 1 秒會顯示 `--:--`）。PC 的 Game 視窗有操作面板：**Start**／**Reset**、目前階段；同步鎖的拉桿滑桿和 `UNLOCK` 時的 **Pull exit lever** 是 VR 抓不到拉桿時的備用操作。
7. **擺位**：PC 螢幕要背對實體玩家。Quest Link 時 Game 視窗會鏡像頭盔畫面，實體玩家看到就能直接讀到 VR 門上的旋鈕目標。

### 5. 開始一局

1. 確認 LCD 第 1 行是 `CROSS DEFUSE`（`IDLE`），5 條線都插著、鑰匙在 OFF 並放在鑰匙盒裡、小門關好。
2. 在 Unity 按 **Start**：Unity 送 `START`，樹莓派開局，TM1637 和 VR 一起從 05:00 往下數，點矩陣畫出地圖。
3. 照[一局怎麼玩](#一局怎麼玩)合作通關。
4. 結束後把鑰匙和線放回去、關好小門，再按 **Reset** 或 **Start**（進過拔線階段的局，Unity 會先跳出提示，確認後才送出）。

> 測試時也可以不用 Unity：伺服器加 `--debug`，用 `fake_unity.py --remote` 當遙控器打 `start`／`reset`，`solved UNLOCK` 可以代替 VR 拉下出口拉桿（見 rpi-server/README「開局與重開」）。熱點上不要開不加 `--remote` 的 `fake_unity.py`，它會跟 Unity 搶連線。

## 測試

實際跑過的結果整理在 [docs/test-log.md](docs/test-log.md)。

| 對象 | 怎麼測 | 需要硬體嗎 |
|---|---|---|
| 樹莓派伺服器 | `cd rpi-server && python -m pytest`（遊戲邏輯、地圖生成 1000 個種子、出題、同步鎖、拔線與結尾、連線與探測、亂碼、整局流程、部署設定） | 不用 |
| Arduino 韌體 | `bash arduino/tests/run.sh`（g++ 編 Mega、Uno 腳位各一次：Mega 730、Uno 623 項；Linux／WSL／MSYS2） | 不用 |
| Arduino 接線 | Wokwi 模擬（[arduino/wokwi/README.md](arduino/wokwi/README.md)） | 不用 |
| Unity | 桌面 Play＋PC 上的 `server.py`＋`fake_arduino.py`（見 [unity/README.md](unity/README.md)） | 不用 |
| Arduino 實機 | Serial Monitor 手打指令單獨測各模組；`arduino/tools/serial_burst.py` 壓力測試（`loopmax_us` 要在 5000 以內） | Mega |
| 端到端 | 樹莓派＋Mega＋Unity（或 `fake_unity.py`）跑一整局 | 全部 |

## 專案結構

```
cross-defuse/
├── README.md
├── CONTRIBUTING.md            Git 協作流程與規範
├── protocol/PROTOCOL.md       通訊協定（所有指令）
├── manuals/puzzle-rules.md    謎題規則（燈色、拔線表；VR 牆上的線索照這份）
├── unity/                     VR 端（Unity 專案）
├── rpi-server/                樹莓派遊戲伺服器（Python）、假 Arduino／假 Unity、pytest、systemd 設定
├── arduino/
│   ├── bomb_firmware/         實體炸彈韌體（腳位在 pins.h、模組開關與參數在 config.h）
│   ├── tests/                 電腦上跑的測試
│   ├── tools/                 實機壓力測試、開機程式測試、蜂鳴器掃頻
│   └── wokwi/                 Wokwi 模擬接線
├── hardware/                  零件表、供電、接線表；enclosure/ 炸彈盒
├── max78000/                  語音控制平台（未實作，只有說明）
├── docs/                      報告、簡報、測試紀錄、開發日誌、繳交檢查清單
└── .github/                   PR 模板、Discord 通知
```

## 分支與工作流程

完整規則見 [CONTRIBUTING.md](CONTRIBUTING.md)。

```
main          穩定版本；只在里程碑時從 dev 合併並打標籤（v0.1、v0.5、v0.9、v1.0-submission）
 └ dev        整合分支；平常所有 PR 的目標
    ├ feature/…   新模組、新功能
    ├ fix/…       修 bug
    └ docs/…      只改文件
```

- 所有修改都走 Pull Request、base 選 `dev`，用 Create a merge commit 合併，**合併後不刪分支**（保留每一步的紀錄），所以下面的分支都已經合併完。
- 只動自己負責的資料夾可以自己合併；動到共用檔案（協定、手冊、README、`docs/` 等）或對方的資料夾要對方 Approve。`dev` → `main` 要兩人都實際跑過、對方 Approve。
- commit 格式：`<類型>(<範圍>): <說明>`，例如 `feat(arduino): 方向鈕與點矩陣`。類型 `feat`／`fix`／`docs`／`refactor`／`test`／`chore`，範圍 `vr`／`rpi`／`arduino`／`max`／`protocol`／`hw`／`docs`。

| 分支 | 內容 | PR |
|---|---|---|
| **Arduino（實體炸彈韌體）** | | |
| `feature/hw-firmware-base` | ① 韌體骨架、指令解析、Wokwi | #8 |
| `feature/hw-countdown` | ② TM1637 倒數、蜂鳴器、LCD、失誤燈 | #12 |
| `feature/hw-dpad-matrix` | ③ 方向鈕、點矩陣、單排排線腳位 | #18 |
| `feature/hw-button` | ⑤ 按鈕：常閉大按鈕＋RGB、短按／長按判題 | #26 |
| `feature/hw-sync` | ④ 同步鎖：旋鈕 `POT`、`LEVER` 轉 SG90 | #32 |
| `feature/hw-wires` | ⑥ 拔線 | #34 |
| `feature/hw-mega` | ⑦ 全部模組接在 Mega 上、壓低 `loop()` 時間 | #37 |
| `feature/hw-finale` | ⑧ 結尾、提示音、伺服馬達限速、已解線索不亮 | #44 |
| `fix/hw-cleanup` | 繳交前整理：拿掉摩斯碼殘留、過時註解，README 補現況 | #48 |
| `fix/hw-servo-dir` | 同步鎖 SG90 指針方向對調 | #56 |
| **樹莓派（遊戲伺服器）** | | |
| `feature/rpi-server-base` | ① 伺服器骨架、握手、假 Arduino／假 Unity | #10 |
| `feature/rpi-game-loop` | ② 倒數、`STATE`、失誤、`GAME_OVER` | #11 |
| `feature/rpi-protocol-v0.4` | 改成協定 v0.4（`START`／`RESET`、seq、尖刺球冷卻、結尾開關） | #22 |
| `feature/rpi-map-platform` | ③ 隨機地圖、`MAP`／`POS`、平台移動 | #23 |
| `feature/rpi-puzzles` | 出題、進 `SYNC` 的條件 | #25 |
| `feature/rpi-sync` | ④ 同步鎖：`POT`／`LEVER` 轉送與判定 | #27 |
| `feature/rpi-stages` | ⑤ 拔線、結尾、勝利 | #33 |
| `feature/rpi-probe` | 協定 v0.5：探測 Arduino 卡在開機程式、重新開埠 | #36 |
| `feature/rpi-deploy` | ⑥ systemd 開機自動啟動 | #38 |
| `fix/rpi-boot-wait` | 開機等待時不送資料、握手逾時重新開埠；摩斯碼預設關、範本開結尾 | #47 |
| `fix/rpi-cleanup` | 繳交前整理：沒裝 pyserial 時跳過、README 補完整一局與開發順序 | #50 |
| **VR（Unity）** | | |
| `feature/unity-setup` | Unity 專案、接收 `STATE` 同步倒數 | #20 |
| `feature/vr-start-reset` | 開局／重設面板（`START`／`RESET`、逾時重送、重設前提示） | #29 |
| `feature/vr-map-platform` | 地圖、平台、同步鎖流程 | #41 |
| `feature/vr-platform-rider`、`feature/vr-round-results` | 載人平台、尖刺球、牆上線索、拔線表、3D 拉桿、結果面板（前者併在 #42） | #42 |
| `feature/vr-unlock-dial` | 出口拉桿 `SOLVED,UNLOCK`、門上的同步鎖刻度與指針 | #45 |
| `fix/vr-idle-home` | 回到待機時平台和玩家回起點、Build Settings 只留 Main | #46 |
| `fix/vr-first-open`、`fix/vr-welcome-dialog` | 第一次開專案不跳 VR 範本歡迎視窗、教學初始場景改 Main | #51、#52 |
| `docs/unity-readme` | 重寫 `unity/README.md` | #53 |
| `fix/vr-exit-lever-grab` | 出口拉桿從抓住那一刻開始算（射線抓不會一抓就拉下） | #54 |
| `fix/vr-button-clue-light` | 按鈕規則牌提醒 VR 玩家問按鈕燈的顏色 | #55 |
| `fix/vr-quest-hud` | 頭盔面板遊戲中縮成一行放視野下緣、倒數移到下方中間、斷線時倒數 `--:--`、結果牌擺在正前方 | #57 |
| `feature/vr-spike-view` | VR 只看得到平台周圍 5×5 的尖刺球 | #58 |
| `fix/vr-lever-layout` | 拉桿降低、刻度盤抬高，拔線時收起拉桿 | #59 |
| `feature/vr-atmosphere` | 夜空、霧、懸空深淵和金屬材質；刻度盤、規則牌改不吃光 | #60 |
| `feature/vr-audio-haptics` | 音效和手把震動（失誤、解開、平台移動、爆炸、成功、最後 30 秒心跳） | #61 |
| `feature/vr-escape-room` | 密室場景：雷射地板、出口門與 EXIT、牆上同步鎖控制台、第 2 個房間、拔線表、籠子裡的出口拉桿 | #62 |
| `feature/vr-escape-ending` | 逃脫成功時房間 2 後牆打開、結果牌顯示剩餘時間和失誤、修結尾穿模 | #63 |
| （直接在 `dev`） | 組員 12/10 的 Quest 單機操作與拉桿底座（8d2e9b3）、Quest 材質修正（295d205） | — |
| **硬體** | | |
| `feature/hw-enclosure` | 零件表、供電、接線表、炸彈盒（11 月的初版） | #9、#13、#16、#19、#40 |
| `docs/hw-final` | 繳交版硬體文件：模組化外殼的產生腳本與 STL、實際接線與照片、試裝結果，刪除舊盒子初稿 | #64 |
| **協定與文件** | | |
| `docs/protocol-v0.3`、`docs/protocol-v0.4`、`docs/protocol-v0.5` | 通訊協定各版與謎題規則 | #7、#14、#35 |
| `docs/git-workflow`、`docs/merge-rule`、`docs/merge-rule-v2`、`docs/repo-rules` | Git 協作流程、合併規則、分支保護 | #1、#5、#15、#6 |
| `docs/phased-plan`、`docs/member-info` | 分階段計畫、成員資料 | #2、#4 |
| `docs/readme-v0.4`、`docs/readme-v0.1`、`docs/readme-v0.9` | 根 README 各版 | #21、#30、#49 |
| `docs/rpi-deploy` | 樹莓派實機部署紀錄 | #17 |
| `docs/final-report` | 定稿報告 | #28 |
| `docs/dev-log` | 開發日誌與週記（長期分支，每週合併一次） | #24、#39 |
| `feature/discord-notify` | GitHub 動態通知到 Discord | #3 |
| `dev` → `main` | 里程碑 `v0.1`、`v0.5`、`v1.0-submission` | #31、#43、繳交 |

## 成員分工

| 成員 | 學號 | 負責項目 |
|---|---|---|
| 江翰霖 | 113511221 | VR 端：Unity 專案與密室場景、載人平台、尖刺球與碰撞、牆上線索、拔線表、同步鎖拉桿、結果面板、開局／重設面板、PC 端 UDP 通訊、Quest 單機版（#20、#29、#41、#42、12/10 的 Quest 單機操作） |
| 馮奕勛 | 113511108 | 實體端：Arduino 韌體、樹莓派遊戲伺服器、硬體與模組化炸彈盒、repo 管理；VR 端最後補完的出口拉桿、門上的同步鎖刻度與指針、回到待機時平台回起點、第一次開專案的設定、按鈕規則牌、`unity/README`、頭盔面板與倒數位置、5×5 視野、拉桿位置、場景氣氛與音效、密室場景與逃脫演出（#45、#46、#51–#55、#57–#63） |
| 共同 | — | 玩法與謎題規則、通訊協定、整合測試、報告、簡報、demo 影片 |

## 疑難排解

| 症狀 | 可能原因 | 解法 |
|---|---|---|
| Unity 收不到樹莓派的訊息，但樹莓派 log 有 `pc 位址設為 …:5006` | Windows 把熱點當成公用網路，防火牆擋 UDP | 熱點的網路設定檔改成私人網路；防火牆詢問時允許 Unity／Python 使用私人網路 |
| PC 和樹莓派 ping 不到 | 不在同一個網路，或校園 Wi-Fi 隔離裝置；樹莓派開機時熱點還沒開，連到別的網路 | 兩邊連同一個手機熱點，**熱點要比樹莓派先開**；`ping -4 172.20.10.14` |
| 樹莓派找不到 Arduino | 序列埠路徑不對 | `ls /dev/serial/by-id/` 查詢後更新 `config.yaml` |
| 序列埠 Permission denied | 帳號不在 `dialout` 群組 | `sudo usermod -aG dialout $USER`，登出再登入 |
| 遊戲中炸彈停住幾秒 | Mega 重開機（按到 RESET、電壓不穩）後卡在開機程式 | 不用處理：樹莓派每 2 秒探測，5 秒沒回應就重新開埠、補送整局，倒數照走（協定 v0.5，實測最慢約 7 秒恢復） |
| 開局後一直進不了同步鎖 | `config.yaml` 開了 `features.morse`（沒有摩斯碼模組） | 維持 `false`（範本的設定） |
| 點矩陣全亮或完全不亮 | 接觸不良（MAX7219 收不到指令時會停在全亮） | 插緊或焊好點矩陣的線；韌體每秒重送設定，接好後會自己恢復 |
| 蜂鳴器一直嗡嗡叫 | TM1637、點矩陣的電流讓共用的 GND 起伏 | 蜂鳴器的 GND 單獨拉一條線回 Mega（見 hardware/README「供電」） |
| 樹莓派不穩、自己重開 | 供電不足；VR 拉桿快速來回拉時 SG90 跟著甩，電流尖峰拉低電壓 | 韌體已限制伺服馬達轉速（12/9 實機確認快速來回拉不會再重開；12/10 重新接線後又發生一次，見 [docs/test-log.md](docs/test-log.md)「穩定性與供電」）；`vcgencmd get_throttled` 要是 `throttled=0x0`；行動電源 A 口要能給 5V 3A，SG90 旁的 470 µF 要接（見 hardware/README「供電」） |
| 開 Unity 專案跳出升級提示 | Unity 版本不同 | 安裝「軟體環境」指定的版本 |
| 場景出現 Missing Script／Missing Prefab | `.meta` 檔缺失 | 用 `git clone` 取得完整專案 |

## AI 使用說明

| 用途 | 工具 |
|---|---|
| 輔助整理課程規定、發想玩法與謎題、撰寫提案與定稿報告初稿 | Claude（Anthropic） |
| 產生提案與定稿報告的預期完成示意圖 | Canva AI 圖像生成 |
| 輔助規劃 repo 結構、Git 協作流程、通訊協定、開發日誌與文件 | Claude（Anthropic） |
| 輔助撰寫 Arduino 韌體（含提示音設計）、樹莓派伺服器、測試程式的初稿與除錯 | Claude（Anthropic） |
| 輔助撰寫模組化炸彈盒的 3D 模型產生腳本（Python，輸出 STL／DXF）與組裝步驟 | Claude（Anthropic） |
| 輔助撰寫 Unity 專案建立與倒數同步（PR #20）；地圖、載人平台、同步鎖、尖刺球、牆上線索、拔線表、結果面板（PR #41、#42） | OpenAI Codex |
| 輔助撰寫 Unity 的 Start／Reset 面板與 UDP 指令收送、確認回覆與逾時重送，並用本機伺服器和假 Arduino 驗證開局、重設與倒數（PR #29） | OpenAI Codex |
| 輔助撰寫 Unity 的出口拉桿、門上的同步鎖刻度與指針、回到待機時平台回起點、第一次開專案的設定、按鈕規則牌、`unity/README`、頭盔面板與倒數位置、5×5 視野、拉桿位置、場景氣氛、音效與手把震動、密室場景與逃脫演出（PR #45、#46、#51–#55、#57–#63）；VR 用的貼圖和音效由 Python 腳本產生（`unity/tools/`） | Claude（Anthropic） |
| 剪接 demo 影片（實體與 VR 畫面左右並排） | Claude（Anthropic） |
| 輔助審查 Unity 的 PR（UDP 收包、Wi-Fi 斷線後重連、封包行尾 `\r`、協定對照） | Claude（Anthropic） |

AI 產出的程式和文件都經負責的組員閱讀、修改，並在電腦上的測試或實機跑過後才合併。

## 參考資料

- Steel Crate Games, *Keep Talking and Nobody Explodes*
- 課程講義：MechaXRLab2026 Lecture 1–6、Raspberry Pi Lab 1–3
- Library：TM1637（Avishay Orpaz）、LiquidCrystal I2C（Frank de Brabander）、LedControl（Eberhard Fahle）、pyserial、PyYAML
