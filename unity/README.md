# unity/：VR 端

VR 玩家看到的密室、平台、尖刺球、牆上線索、同步鎖的門和拉桿、拔線表，以及 PC 上給操作者的開局／重設面板。Unity 跑在 PC 上，經 Quest Link 串流到 Meta Quest 3S（不 build 進頭盔）；遊戲狀態全部來自樹莓派伺服器（`rpi-server/`），Unity 只負責顯示和回報 VR 玩家做了什麼。

## 1. 這個資料夾是什麼

Unity 專案在 `unity/CrossDefuseVR/`，從 Unity 的 VR 範本（Virtual Reality Template）建立。**我們寫的只有 `Assets/_Project/`**，其他資料夾是 VR 範本和套件（`Samples/XR Interaction Toolkit/3.5.1/` 的 Starter Assets 提供 XR Origin、`TextMesh Pro/`、`VRTemplateAssets/`、`Scenes/SampleScene` 等），保留原樣。

```
Assets/_Project/
├── Scenes/Main.unity              遊戲場景（唯一的遊戲場景，Build Settings 也只有它）
├── Scripts/
│   ├── Network/ServerCountdown.cs   UDP 收送、倒數顯示、階段、開局資料、帶 seq 的事件重送
│   └── Game/
│       ├── DesktopRoundControls.cs  PC 上的操作面板（Start／Reset、拉桿滑桿、Pull exit lever、重設前確認）
│       ├── MapGrid.cs               依 MAP 建 8×8 地圖格
│       ├── TrapField.cs             尖刺球、碰撞與墜落判斷（送 FAIL,TRAP）、測試地板的顯示
│       ├── PlatformRider.cs         平台依 POS 移動並載著玩家；掉下去傳回平台；回待機時回起點
│       ├── PuzzleClues.cs           按鈕規則牌（停在線索 1 旁才出現）、拔線表（DEFUSE 時出現）
│       ├── VrSyncLever.cs           同步鎖拉桿（SYNC 左右擺送 LEVER）＝出口拉桿（UNLOCK 往自己拉下）
│       ├── SyncDial.cs              門上的 0–9 刻度盤：旋鈕目標、實體旋鈕的指針（執行時建立）
│       ├── WorldRoundResult.cs      一局結束的結果牌
│       └── HitVignette.cs           失誤時視野外圈泛紅
└── Resources/HitVignetteOverlay.shader   紅框用的 shader（single-pass instanced）
```

## 2. 需要什麼

| 項目 | 版本／說明 |
|---|---|
| Unity Hub＋**Unity 6000.6.0f1** | 用別的版本開會改到專案設定檔；不用另外加模組 |
| 套件（`Packages/manifest.json`） | XR Interaction Toolkit 3.6.0、OpenXR 1.18.0、Meta OpenXR 2.6.1、URP 17.6.0 |
| 伺服器 | `rpi-server/`（Python 3.10 以上）；可以在同一台 PC 上跑 |
| 頭盔（選用） | Meta Quest 3S＋PC 上的 Meta Horizon Link。**只想看流程不用頭盔**，Play 之後用 PC 面板操作 |

## 3. 開專案

1. Unity Hub → **Add** → **Add project from disk** → 選 `unity/CrossDefuseVR/`，版本選 6000.6.0f1。第一次匯入要幾分鐘。
2. 打開後如果跳出「VR Project Template」歡迎視窗，按 **Close**。
3. **一定要開 `Assets/_Project/Scenes/Main.unity`**（Project 視窗雙擊）。第一次開專案可能停在空白場景（Untitled）或範本的 `SampleScene`；那是範本的示範房間，不是我們的遊戲。
4. Console 預期會看到（都不影響執行）：
    - 黃字 `Serialized file "Assets/TextMesh Pro/Fonts/LiberationSans.ttf.meta" contains a TrueTypeFontImporter object at version 2, below the supported minimum (4)…`（範本附的字型）
    - 黃字 `The following asset(s) located in immutable packages were unexpectedly altered…`（套件快取裡的 URP 設定，視窗下方狀態列也會一直顯示這行）
    - 伺服器還沒開就按 Play：黃字 `Countdown UDP: ConnectionReset. Will retry.`，伺服器開了就會自己連上
    - 沒接頭盔不會有紅字（12/9 用乾淨 clone 實測：紅字 0、黃字 2）

## 4. 不用硬體、不用頭盔，跑一整局

用假 Arduino 代替炸彈盒，Unity 直接在 PC 上 Play，用 Game 視窗和左上角的面板操作。

1. 照 [rpi-server/README.md](../rpi-server/README.md) 的「在 PC（Windows）上執行」建好虛擬環境，開兩個終端機（都先 `cd rpi-server` 並啟用 `.venv`）：
    ```bash
    python tools/fake_arduino.py      # 終端機 1：假 Arduino
    python server.py                  # 終端機 2：伺服器（加 --seed 1 每次地圖和答案都一樣）
    ```
    **不要開 `fake_unity.py`**：它跟 Unity 都收 port 5006，同一台電腦只能開一個。`config.example.yaml` 是 demo 設定（`features.finale: true`，有結尾）。
2. `Main` 場景裡 `CountdownText` 的 **Server Countdown → Server Address** 是 `127.0.0.1`（預設）。按 **Play**：倒數從 `--:--` 變成 `05:00`，左上角面板顯示 `Ready to start`。第一次執行 Windows 防火牆詢問時，允許 Unity Editor 和 Python 使用私人網路。
3. 按面板的 **Start**。假 Arduino 和伺服器 log 會印出地圖、`CFG,SYNC,<旋鈕目標>,<拉桿目標>`、`CFG,WIRES,<線號>`。
4. **探索（EXPLORE）**：在假 Arduino 打 `w` `a` `s` `d` 移動平台（`@`），先停到 `1` 旁邊看按鈕規則牌，再打 `solved BUTTON` 當作實體按鈕解開，然後把平台移到 `E`。避開 `T`（尖刺球）：桌面模式也會被撞，撞到畫面外圈泛紅、失誤 +1。
5. **同步鎖（SYNC）**：前方出現一扇門，上面寫 `KNOB TARGET <n>`，0–9 刻度裡的目標是橘色。假 Arduino 打 `aim`（或 `pot 0`～`pot 100`），門上的紅色指針會轉到那裡。面板上的拉桿滑桿拉到拉桿目標（面板顯示 0–9 的值）。兩邊都對準、維持 1.5 秒就進下一關。
6. **拔線（DEFUSE）**：門消失，左前方出現拔線表。假 Arduino 打 `cut <CFG,WIRES 的線號>`。
7. **結尾（UNLOCK → FINAL）**：拉桿變直立、橘色，面板出現 **Pull exit lever**（等於 VR 玩家把出口拉桿拉下）。按下後拉桿變綠色（倒向玩家，會跑出 Game 畫面下緣），面板顯示 `Key box open: turn the key ON`。假 Arduino 打 `solved FINAL`（拆彈鑰匙轉到 ON）。
8. **結果（OVER）**：前方出現結果牌 `DEFUSED`。再玩一局按 **Start**，或按 **Reset** 回到待機（平台和玩家回到起點）；進過拔線的局會先跳出確認，提醒把線插回去、鑰匙轉回 OFF 放回鑰匙盒並把小門關好。

## 5. 連實體（樹莓派＋Mega）

1. 炸彈盒開機照 [rpi-server/README.md](../rpi-server/README.md) 的「開機到能玩」：先開 iPhone 熱點、再接電，約 1 分鐘後 TM1637 顯示 `05:00`。
2. PC 連同一個熱點，Windows 把這個網路設成**私人網路**（公用網路會擋 UDP）。
3. Play 前把 `CountdownText` 的 **Server Address** 改成 `172.20.10.14`（樹莓派在 iPhone 熱點上的固定 IP）。**只能填 IPv4**，不能填 `rpi-01.local`。
4. 這個欄位存在 `Main.unity` 裡，**改完不要 commit**；測完改回 `127.0.0.1`，或 `git restore unity/CrossDefuseVR/Assets/_Project/Scenes/Main.unity`（這次沒有要改場景時）。
5. 按 Play → 面板 `Ready to start` → **Start**，TM1637 和 VR 一起從 05:00 往下數。之後照「一局怎麼玩」（根目錄 [README.md](../README.md)）由兩位玩家合作。

## 6. 戴 Quest

頭盔是**課程的上課器材**（Meta Quest 3S），demo 和錄影前要先跟助教確認借用時間。

1. PC 開啟 **Meta Horizon Link** 並登入，確認 **Settings → General → OpenXR Runtime** 是 Meta Horizon Link；Unity 的 **Project Settings → XR Plug-in Management** 桌面（Windows）分頁已勾選 **OpenXR**（專案已經設好）。Horizon Link 版本：（12/10 實測後補）
2. PC 和頭盔連同一個網路（要連得到樹莓派，所以 demo 時是同一個手機熱點；畫面卡頓時改用 Link 線）。
3. 戴上頭盔，按右手把的 **Meta 鍵** → 狀態列開啟快速設定 → **Link** → 打開 **Use Air Link** → 選這台 PC。
4. 第一次連線按 **Pair**，核對頭盔和 PC 上的配對碼，在 PC 按 **Confirm**，再回頭盔按 **Launch**；看到 Link 的介面就是連上了。
5. 先啟動伺服器，再在 Unity 按 **Play**，頭盔裡就是遊戲畫面。

VR 玩家要做的事：

- 站在平台上，平台由實體玩家用方向鈕移動；平台以外是虛空，走出平台會被傳回平台中央，探索時算一次失誤
- 平台停在線索格旁時讀按鈕規則牌；閃開尖刺球
- 同步鎖：看門上的刻度報旋鈕目標和指針位置給實體玩家；抓住拉桿左右擺，對準實體 LCD 上的拉桿目標
- 拔線：讀拔線表，聽實體玩家報序號、告訴他拔哪一條
- 結尾：拉桿變橘色時抓住、往自己拉下

手把按鍵（移動、轉向、抓取）：（12/10 實測後補）

PC 面板給操作者用（Start／Reset；VR 抓不到拉桿時，SYNC 的拉桿滑桿和 UNLOCK 的 **Pull exit lever** 是備用）。**PC 螢幕要背對實體玩家**：Link 時 Game 視窗會鏡像頭盔畫面，實體玩家看到就能直接讀到門上的旋鈕目標。

## 7. 各階段 VR 和 PC 面板會看到什麼

| 階段 | VR 畫面 | PC 面板 |
|---|---|---|
| 沒連上 | 倒數 `--:--` | `Waiting for server...` |
| `IDLE` 待機 | 測試地板、前方的平台、倒數 `05:00` | `Ready to start`、**Start** |
| `EXPLORE` 探索 | 地板消失，只剩 8×8 地圖格和平台；尖刺球；停在線索 1 旁出現按鈕規則牌；被撞或掉下去時外圈泛紅 | `Explore: find the clue and exit  \|  Strikes: <n>` |
| `SYNC` 同步鎖 | 面前的拉桿（左右擺）；前方門上的 0–9 刻度、`KNOB TARGET <n>`、實體旋鈕的紅色指針 | `Sync lock: align the knob and lever`、拉桿滑桿（不顯示旋鈕目標） |
| `DEFUSE` 拔線 | 門消失，左前方出現拔線表 | `Sync unlocked: pull the correct wire` |
| `UNLOCK` | 拉桿回到直立、變橘色 | `Exit lever unlocked: pull it down`、**Pull exit lever**；拉下後 `Exit lever pulled: opening the key box...` |
| `FINAL` | 拉桿綠色、停在拉下的位置 | `Key box open: turn the key ON` |
| `OVER` 結束 | 結果牌：`DEFUSED`，或 `ROUND FAILED`＋原因（`Time ran out`／`Too many strikes`／`Wrong wire pulled`） | 結果文字、**Start**／**Reset** |

## 8. 通訊

Unity 只開一個 UDP socket，收 port **5006**、送到伺服器的 **5005**，一個封包一行文字。格式和規則以 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 為準。

- **收**：`STATE`（倒數、失誤、已解模組、階段、平台位置；每 200 ms）、`MAP`、`POS`、`MODULES`、`CFG,SYNC`、`POT`、`GAME_OVER`、`ACK`。其他訊息（`STAGE`、`GAME_START` 等）不處理，階段一律看 `STATE`；不回 `ERR`。
- **送**：
    - `HELLO`：超過 1 秒沒收到 `STATE`，或開局資料（`MODULES`、`CFG,SYNC`、`MAP`、`POS`）、結果還沒收齊時，每秒送一次請伺服器補送
    - `START`、`RESET`、`FAIL,<seq>,TRAP`、`SOLVED,<seq>,UNLOCK`：帶 seq（Unity 啟動時的 Unix 毫秒往上加），200 ms 沒收到 `ACK` 就重送，最多 4 次；一次只等一筆。`SOLVED,UNLOCK` 4 次都沒 `ACK` 而且還在 `UNLOCK`，隔 1 秒換新 seq 再送
    - `LEVER,<0–100>`：只在 `SYNC`；變化超過 2 就送，沒動也每 200 ms 補送

## 9. 疑難排解

| 症狀 | 原因 | 處理 |
|---|---|---|
| 一直 `--:--`、面板 `Waiting for server...` | 伺服器沒開、Server Address 填錯、防火牆擋 UDP、熱點被 Windows 當成公用網路 | 先開伺服器；確認 IP（同一台 PC `127.0.0.1`、樹莓派 `172.20.10.14`）；`ping -4 172.20.10.14`；熱點改私人網路、防火牆允許 Unity Editor |
| Console 紅字 `Could not open countdown UDP port 5006` | 同一台電腦已經有程式佔用 5006（沒加 `--remote` 的 `fake_unity.py`、另一個 Unity） | 關掉它再按 Play |
| Console 紅字 `Server Countdown needs an IPv4 address.` | Server Address 填了主機名稱或格式不對 | 只能填 IPv4，例如 `172.20.10.14` |
| 按 Start 沒反應 | 伺服器 log 寫 START「比這局 START 舊」：Unity 的電腦時鐘比之前慢 | 重開伺服器 |
| 進遊戲後畫面是範本的房間 | 開到 `SampleScene` | 開 `Assets/_Project/Scenes/Main.unity` |
| 材質粉紅色 | URP 還沒匯入完 | 等匯入完，或重開專案 |
| 頭盔黑畫面、沒有畫面 | OpenXR Runtime 不是 Meta Horizon Link，或 Link 沒連上 | 見「戴 Quest」第 1、3 步 |
| 結尾按不了 Pull exit lever | 伺服器 `features.finale` 是 `false`（拔對線直接結束），或還沒進 `UNLOCK` | 用 demo 設定（`config.example.yaml`） |
| `git status` 出現 `ProjectSettings/` 底下幾個檔被改 | Unity 開專案時重寫，只差換行字元 | 不要 commit：`git restore` 那幾個檔 |

## 10. 協作規則與已知限制

- 我們寫的檔案都放在 `Assets/_Project/` 底下（`Scenes/`、`Scripts/Network/`、`Scripts/Game/`、`Resources/`），和範本、套件分開。
- 主場景 `Main.unity` 同一時間只由一個人改；要改場景前先在 Discord 說一聲，改場景單獨開一個 PR（場景檔衝突沒辦法手動合併）。能用腳本在執行時建立的東西就用腳本（例如 `SyncDial`）。
- `.meta` 一定要和對應的檔案一起 commit（漏掉會出現 Missing Script）；專案用 Force Text 序列化。
- 用 Unity 6000.6.0f1；改 `ProjectSettings/` 或場景檔前先關 Unity，否則 Unity 會用記憶體裡的設定蓋回去。
- 已知限制：摩斯碼線索、手把震動沒做（失誤用視野紅框提示）；不解析 `STAGE`（階段最多晚 200 ms）；掉出平台和被尖刺球撞到一樣送 `FAIL,TRAP`（只在探索時算失誤）；拉桿本身沒有刻度（實體 SG90 指針和 LCD 上的目標才看得到）。
