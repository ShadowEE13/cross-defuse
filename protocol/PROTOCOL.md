# 通訊協定 PROTOCOL

> **狀態：v0.5（2026-11-27）**：v0.4（2026-11-21 定案）之後只加了「倒數中 Arduino 卡在開機程式」的偵測與恢復（4.1），訊息格式不變。改成新玩法（格子密室＋實體拆彈）後，v0.2 的模組與指令大多已經刪除或改名，請以這份為準。之後要改訊息或規則，升 v0.6 並寫進變更紀錄；第 6 節的待決定項目多半是試玩後調數值，不影響訊息格式。
> 各模組的規則表（燈色對數字、摩斯單字對頻率、拔線表）寫在 [`manuals/puzzle-rules.md`](../manuals/puzzle-rules.md)，這份只定訊息格式。
> 新增或修改任何指令時，請在**同一個 commit** 更新這份文件，並在 PR 勾選「協定有變動」。

## 1. 連線總覽

| 連線 | 介面 | 參數 |
|---|---|---|
| PC（Unity）⇄ 樹莓派 | Wi-Fi UDP | 樹莓派接收 port `5005`；PC 接收 port `5006` |
| 樹莓派 ⇄ Arduino Mega 2560 | USB Serial | 115200 baud，8N1 |
| 樹莓派 ⇄ MAX78000（選做） | USB Serial | 115200 baud，8N1 |

實體炸彈上的顯示都接在 Arduino 上，由 Arduino 依收到的訊息自己更新：8×8 LED 點矩陣（MAX7219，依 `MAP`、`POS`）、TM1637 倒數（依 `STATE`）、16×2 LCD（序號、摩斯頻率、拉桿目標）、3 顆失誤燈（見 4.7），以及結尾開蓋的伺服馬達。

### 分工原則

- **樹莓派是唯一的狀態來源。** 倒數、失誤次數、隨機地圖、平台位置、目前階段、哪些模組已解除，都由樹莓派決定。
- **樹莓派出題，看得到結果的那一端判題。** 每局的答案由樹莓派隨機產生，用 `CFG` 告訴 Arduino；按鈕、摩斯碼、拔線、拆彈鑰匙由 Arduino 判斷，尖刺球有沒有碰到 VR 玩家、VR 拉桿有沒有拉下由 Unity 判斷，都用 `SOLVED`／`FAIL` 回報。失誤次數與勝負仍由樹莓派記錄。同步鎖要同時看兩邊的數值，由樹莓派判斷。
- **階段由樹莓派明確送出。** 樹莓派用 `STAGE` 通知目前階段，Unity 和 Arduino 只開放該階段的操作，不自己從 `solved_mask` 推算流程。
- Unity 只負責 VR 畫面與互動；Arduino 只負責讀取實體輸入、驅動燈號與顯示，兩邊都不自己計算遊戲狀態。

這三條原則的理由見第 7 節。

## 2. 訊息格式

沿用 RPi Lab 3 的做法：ASCII 文字，一行一則訊息，以 `\n` 結尾。

```
指令[,參數1,參數2,...]\n
```

- 指令全大寫，用底線分隔，例如 `GAME_START`
- 參數以逗號分隔，不含空白
- 一行最多 95 個字元（不含 `\n`）；Arduino 的接收緩衝區是 96 bytes，超過的整行丟掉
- 接收端要忽略 `\r`（Arduino 的 `Serial.println()` 會送出 `\r\n`）
- UDP（PC ⇄ 樹莓派）：**送的時候一個封包只放一行**；收的時候要能處理一個封包裡有多行（照 `\n` 拆開）
- 收到無法解析的行：回覆 `ERR,<原始內容>`，程式不可以因此當掉
- 收到 `ERR`：只記 log，**不回** `ERR`（不然兩端會互相回 `ERR`，例如原始內容有空欄位時）
- 收到 `CFG` 但模組是自己用不到的：直接忽略，不回 `ERR`
- 樹莓派讀取 MAX78000 時，只處理以 `KW,` 開頭的行（如果 MAX78000 有實作握手，再加上 `ACK,HELLO`，見第 6 節），其他行當作除錯訊息忽略（KWS20 範例程式會印出很多 log）

## 3. 模組代號

| bit | 代號 | 模組 | 所在端 | 由誰判定解除 |
|---|---|---|---|---|
| 0 | `BUTTON` | 按鈕（φ25 紅色蘑菇頭按鈕＋燈條） | 實體 | Arduino |
| 1 | `MORSE` | 摩斯碼（LED、旋鈕、LCD） | 實體 | Arduino |
| 2 | `SYNC` | 同步鎖 | 連動 | 樹莓派 |
| 3 | `WIRES` | 拔線拆彈 | 實體 | Arduino |

- `STATE` 中的 `solved_mask`、`MODULES` 中的 `enabled_mask` 都依上表對應 bit 0～3。例如 `5` = bit 0 + bit 2 = `BUTTON` 和 `SYNC`。
- 全部啟用時 `enabled_mask` = `15`。12/3 判斷點進度落後、砍掉摩斯碼時（`rpi-server/config.yaml` 的 `features.morse: false`）是 `13`。
- 結尾（`UNLOCK`、`FINAL`）也用同一種方式開關：`features.finale: false` 時，拔對線就直接 `GAME_OVER,WIN,DEFUSED`，不進 `UNLOCK`、`FINAL`（見 3.1）。結尾不是模組、不佔 bit；開關只在樹莓派，Unity 和 Arduino 照收到的 `STAGE`、`GAME_OVER` 走，不用知道開關。
- 開發期間摩斯碼和結尾都先關（`features.morse: false`、`features.finale: false`，`enabled_mask` = `13`），做好再打開。
- 尖刺球（陷阱）、VR 拉桿、拆彈鑰匙不是模組，不佔 bit（事件代號見 3.2）；選做的 MAX78000 語音只是另一種方向輸入（見 4.5），也不佔 bit。
- v0.2 的 `WIRE`（VR 剪線）、`KEYPAD`、`DIST`、`MAZE` 已刪除。`WIRES` 是新的實體拔線，不要和舊的 `WIRE` 搞混。

### 3.1 階段

| 階段 | 什麼時候開始 | 開放的操作 |
|---|---|---|
| `IDLE` | 開機、還沒開局，或 Unity 送 `RESET` 之後 | 握手、`START`（握手後樹莓派就開始廣播 `STATE`，見 4.3） |
| `EXPLORE` | `GAME_START`（樹莓派收到 Unity 的 `START` 後送出，見 4.8） | 平台移動（`DIR`）、`BUTTON`、`MORSE`；被尖刺球撞到（`FAIL,TRAP`）只在這個階段算失誤 |
| `SYNC` | 啟用的 `BUTTON`、`MORSE` 都解除，**而且**平台停在出口 `E`（見下方） | 同步鎖（`POT`、`LEVER`） |
| `DEFUSE` | `SYNC` 解除（出口門打開） | 拔線（`WIRES`） |
| `UNLOCK` | 拔對線（結尾開啟時；關掉時直接 `OVER`，見下方） | VR 玩家面前的拉桿解鎖，等 VR 玩家拉下 |
| `FINAL` | VR 拉下拉桿 | Arduino 用伺服馬達打開實體炸彈的小門（蓋子）；實體玩家拿出裡面的鑰匙，插進面板的鑰匙孔轉到 ON 才通關（見下方「拆彈鑰匙」） |
| `OVER` | `GAME_OVER` | `START` 開新的一局（`STATE` 照常廣播，見 4.3） |

**進入 `SYNC` 的條件**（樹莓派判斷）：下面三個同時成立才送 `STAGE,SYNC`，只滿足一部分就留在 `EXPLORE`。

1. 啟用的 `BUTTON`、`MORSE` 都已解除
2. 平台在出口格 `E`
3. 平台沒有在移動（`move_time_ms` 已結束，平台已經抵達）

- 平台剛移進 `E`：等移動時間結束才送 `STAGE,SYNC`。平台本來就停在 `E`：解除最後一個模組時馬上送。
- 模組都解完、平台還沒到 `E`：平台照常移動。平台先到 `E`、模組還沒解完：平台可以停在 `E` 等，也可以離開。
- `E` 不是陷阱格，尖刺球的晃動範圍也碰不到 `E`，所以平台停在 `E` 等的時候不會被撞到。進入 `SYNC` 後方向鈕沒反應（見下方「其他規則」的「不在目前階段的輸入一律忽略」），平台留在 `E`。

其他規則：

- 倒數從 `EXPLORE` 一直跑到 `FINAL`，鑰匙轉到 ON 才停；`UNLOCK`、`FINAL` 時倒數歸零一樣算輸。
- **結尾關掉時**（`features.finale: false`）：`SOLVED,WIRES` 之後直接 `GAME_OVER,WIN,DEFUSED`，不進 `UNLOCK`、`FINAL`，倒數停在拔對線的那一刻。流程變成 `IDLE` → `EXPLORE` → `SYNC` → `DEFUSE` → `OVER`。
- 不在目前階段的輸入一律忽略，不算失誤。例如 `SYNC` 階段按方向鈕、`EXPLORE` 階段拔線、`FINAL` 以外轉鑰匙。
- 已經解除的模組，Arduino 自己鎖住，不再送 `SOLVED`／`FAIL`；Arduino 重開機後依 `STATE` 的 `solved_mask` 鎖回去。
- `RESET` 任何階段都接受：結束目前這局（沒有勝負）、回到 `IDLE`（見 4.8）。
- **拆彈鑰匙**（保持型鑰匙開關，只有轉到 OFF 才拔得出鑰匙；鑰匙平常關在小門裡）：Arduino 只認 `FINAL` 中鑰匙**從 OFF 轉到 ON** 的那一下，送 `SOLVED,<seq>,FINAL`。`FINAL` 以外轉鑰匙一律忽略、不算失誤；進入 `FINAL` 時鑰匙已經在 ON（上一局沒轉回去），要先轉回 OFF 再轉 ON 才算。
- **每局結束**：把鑰匙轉回 OFF、拔出來放回小門，**拔掉的線插回去**（只要玩到 `DEFUSE` 就一定拔過一條），再由 Unity 送 `RESET`；Arduino 回到 `IDLE` 時才關蓋（見 4.8）。`OVER` 時蓋子保持打開。從 `OVER` 直接 `START` 的話，Arduino 收到 `GAME_START` 時也要關蓋（保險）。
- 拔線在 `DEFUSE` 之前不算；Arduino 在 `GAME_START` 時檢查 5 條線都插著，沒插好就在 LCD 提示，不用回報樹莓派。

### 3.2 其他事件代號

這些不是模組、不佔 bit，只用在 `SOLVED`／`FAIL` 的第三個欄位（見 4.4）：

| 代號 | 誰送 | 意思 |
|---|---|---|
| `TRAP` | PC（Unity） | `FAIL,<seq>,TRAP`：VR 玩家被尖刺球撞到（只在 `EXPLORE` 算，見 4.5） |
| `UNLOCK` | PC（Unity） | `SOLVED,<seq>,UNLOCK`：VR 玩家拉下出口的拉桿（結尾開啟時才有） |
| `FINAL` | Arduino | `SOLVED,<seq>,FINAL`：實體玩家在 `FINAL` 中把拆彈鑰匙從 OFF 轉到 ON（結尾開啟時才有） |

Unity 的 `START`、`RESET`（見 4.8）不是事件，是指令，不放在這張表；但一樣帶 `seq`、等 `ACK`。

## 4. 指令表

### 4.1 連線握手

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `HELLO` | PC → RPi | — | `HELLO` | Unity 啟動時送出；樹莓派以來源 IP 當作 PC 位址。重送規則見下方 |
| `HELLO` | RPi → Arduino / MAX78000 | — | `HELLO` | 開啟序列埠後送出；握手後每 2 秒再對 Arduino 送一次，確認它沒有卡住（見下方「Arduino 卡住的偵測」） |
| `HELLO` | Arduino → RPi | — | `HELLO` | Arduino 開機（`setup()` 結束）時主動送一次 |
| `ACK` | 回覆方 → 發送方 | `HELLO` | `ACK,HELLO` | 握手成功 |

- Arduino 在序列埠被開啟時會自動重新開機，樹莓派開埠後要等約 2 秒（`boot_wait`，這段時間什麼都不送）再送 `HELLO`，之後持續重送直到收到 `ACK`。
- Arduino 開機時主動送 `HELLO`，是為了處理「遊戲中 Arduino 自己重開機」（例如 SG90 啟動電流讓電壓掉下去）：這時序列埠沒有斷，樹莓派察覺不到，只能靠 Arduino 主動說。兩邊都送 `HELLO` 也沒關係，收到就回 `ACK,HELLO`。但 Mega 重開時只要一直收到資料，就會卡在開機程式、這個 `HELLO` 送不出來，所以 v0.5 再加下面的探測。
- **Arduino 卡住的偵測（v0.5）**：Mega 遊戲中自己重開（按到 RESET 鍵、電壓不穩）時，開機程式（stk500v2）只要一直收到資料就不會跳回韌體；樹莓派每 1 秒送的 `STATE` 會讓它一直卡著，畫面停在原樣，序列埠也沒斷，樹莓派原本察覺不到（2026-11-27 實測：停送約 10 秒才恢復；改成只有每 2 秒一行 `HELLO` 時 4 次都沒卡；拔插 USB 很快恢復）。做法：
  1. **探測**：握手完成後，樹莓派每 `probe_interval_sec`（預設 2 秒）對 Arduino 送一次 `HELLO`，Arduino 照舊回 `ACK,HELLO`。Arduino 韌體不用改：收到 `HELLO` 只回 `ACK,HELLO`，不重設遊戲狀態、不清畫面；`SYNC` 中會多送一次目前的 `POT`（4.6），樹莓派照常處理。
  2. **判定卡住**：超過 `probe_timeout_sec`（預設 5 秒，從握手完成或上一次收到 `ACK,HELLO` 算起）沒收到 `ACK,HELLO`，就把 `STATE` 和其他還沒送的行一起停掉，**直接關掉序列埠再重新開**。開埠會讓 Mega 重開（跟拔插 USB 一樣），之後照開埠的流程：等 `boot_wait`（不送任何東西，開機程式就會跳回韌體）→ 送 `HELLO` → 收到 `ACK,HELLO` 後把這局的資料補送給 Arduino（跟遊戲中收到 `HELLO` 一樣），也清 Arduino 的 `seq` 紀錄和 `LEVER`／`POT` 快取。
  3. **只有 `ACK,HELLO` 算數**：卡在開機程式時 Mega 可能回一些不成行的位元組，收到其他行不算 Arduino 活著。
  4. **遊戲照常進行**：重新開埠的這段時間，倒數在樹莓派照走，不算失誤，階段、`solved_mask` 都不變；只是停送給 Arduino，PC 照常收 `STATE`。Arduino 回來後收到補送的資料，TM1637、LCD、點矩陣、失誤燈回到正確的樣子。從卡住到恢復最多約 8 秒（偵測 5 秒＋`boot_wait` 2 秒＋握手），這段時間實體那邊的輸入收不到（Mega 沒在跑韌體）。
  5. **兩種 `HELLO` 不會混在一起**：方向相反。樹莓派送的探測 `HELLO`，Arduino 回 `ACK,HELLO`；Arduino 開機送的 `HELLO`，樹莓派照這一節回 `ACK,HELLO` 並補送整局。Mega 正常重開（沒卡住）時照舊靠開機的 `HELLO` 恢復，不用等探測逾時；樹莓派收到 `ACK,HELLO` 只更新「上次收到的時間」，不交給遊戲邏輯。
  6. **設定值**：兩個數字放在 `config.yaml`，建議名稱 `serial.arduino.probe_interval_sec: 2.0`、`serial.arduino.probe_timeout_sec: 5.0`。`probe_timeout_sec` 要大於 `probe_interval_sec` 的 2 倍，漏掉一次回覆才不會誤判。
  7. 只對 Arduino 做；MAX78000（選做）不探測。
- **Unity 的 `HELLO` 重送**（UDP 會掉包；`HELLO` 掉了，樹莓派就不知道 PC 的位址，什麼都送不過去）：
  1. 送出 `HELLO` 後 1 秒內沒收到 `ACK,HELLO`，就再送一次，每秒一次，直到收到。
  2. 握手成功後，**任何階段**（包括 `IDLE`、`OVER`）超過 1 秒沒收到 `STATE`，就當作斷線，回到第 1 步重新送 `HELLO`。樹莓派中途重開機時會忘記 PC 的位址，靠這條連回來；樹莓派握手後就一直廣播 `STATE`（見 4.3），所以正常時不會觸發。
- 樹莓派收到 **Arduino 的** `HELLO` 時，清除 Arduino 的 `seq` 紀錄（Arduino 重開後 `seq` 從頭算，見 4.4），也清掉「上次轉送的 `LEVER`」和「最新的 `POT`」（見 4.6）。
- 收到 **PC 的** `HELLO` 時，**不清** PC 的 `seq` 紀錄，也不清「這局 `START` 的 `seq`」（4.8）。Unity 送 `HELLO` 的時機很多（啟動、超過 1 秒沒收到 `STATE`、開局資料沒收齊、漏收 `GAME_OVER`），清掉的話上一局晚到的事件就認不出來；Unity 的 `seq` 每次啟動都從當下的 Unix 毫秒開始，重開後一定比重開前大，所以不用清（見 4.4）。開新局也不清任何 `seq` 紀錄。`IDLE` 時收到 `HELLO` 只回 `ACK,HELLO`（還沒有這一局的資料可以補送）。
- **遊戲進行中收到 `HELLO`**（Unity 或 Arduino 重開、剛連上，或 Unity 發現開局資料沒收齊），樹莓派回 `ACK` 後，把這一局的資料重送給對方：`MODULES`、所有 `CFG`、`MAP`、`POS`、`STAGE`，接著立刻送一次 `STATE`（倒數與失誤）。Unity 怎麼檢查開局資料有沒有收齊，見 4.2。
- **`OVER` 階段收到 `HELLO`**：一樣回 `ACK,HELLO`，照上一條補送整局資料和 `STATE`（`STAGE` 是 `OVER`），最後再送 `GAME_OVER`（對 PC 一樣連送 3 次）。用途：Unity 漏收 `GAME_OVER` 時補抓勝負與原因（見 4.3）；Arduino 在 `OVER` 時重開機，也能知道 LCD 要顯示 `DEFUSED` 還是 `BOOM`。

### 4.2 開局資料（樹莓派 → PC / Arduino）

樹莓派收到 Unity 的 `START`（見 4.8）後，依序送出：`MODULES` → `CFG,SERIAL` → `CFG`（每個啟用的模組一行）→ `MAP` → `POS`，然後才送 `GAME_START`。兩端都會收到全部的 `CFG`，用不到的忽略。

**Unity 檢查開局資料有沒有收齊**（UDP 會掉包；Arduino 走 Serial 不用檢查）：

1. Unity 記住這一局收到了哪些：`MODULES`、`CFG,SYNC`、`MAP`、`POS`，以及有沒有收到 `GAME_START`。**收到 `GAME_OVER`、或 `RESET` 回到 `IDLE` 時全部清掉**；`GAME_OVER` 也是 `OVER` 補送的最後一行，所以下一局的資料一定要重新收齊，不會拿上一局的 `MAP` 充數。
2. 什麼時候檢查：收到 `GAME_START` 時；或是 `GAME_START` 本身掉了，收到的 `STATE` 階段已經不是 `IDLE`／`OVER`、但這局還沒收到 `GAME_START` 時。
3. 四個裡面缺任何一個，就送 `HELLO`，樹莓派會補送整局資料（4.1）；補送後還缺，每秒最多再送一次，直到收齊。

只檢查這四個，是因為 Unity 只用到這些（`CFG,SYNC` 的旋鈕目標要顯示在 VR 門上）；其他 `CFG` 是給 Arduino 的。

| 指令 | 參數 | 範例 | 說明 |
|---|---|---|---|
| `MODULES` | `<enabled_mask>` | `MODULES,15` | 這局啟用哪些模組（見第 3 節） |
| `CFG,SERIAL` | `<4 位數>` | `CFG,SERIAL,4827` | 炸彈序號，`0000`–`9999`（固定 4 個字元，前面補 0）。Arduino 顯示在 LCD 第 2 行；拔線的答案依序號最後一位查表 |
| `CFG,BUTTON` | `<模式>,<顏色>,<數字>` | `CFG,BUTTON,HOLD,R,1` | 模式 `TAP`（短按）或 `HOLD`（長按），樹莓派依序號第一位決定（奇數 `TAP`、偶數 `HOLD`）；顏色 `R`（紅）／`B`（藍）／`Y`（黃）／`W`（白）；數字 0–9，是樹莓派依規則表查好的答案。兩種模式按下時燈條都亮這個顏色。`TAP`：按住不到 1 秒就放開才算對。`HOLD`：按住超過 1 秒、在 TM1637 正在顯示的倒數任一位出現這個數字時放開才算對；不到 1 秒就放開算錯 |
| `CFG,MORSE` | `<單字>,<檔位>` | `CFG,MORSE,SLOT,4` | 單字為 4 個大寫英文字母；檔位 0–7 是答案，對應頻率 3.505 + 0.010 × 檔位 MHz。Arduino 依單字閃 LED，旋鈕分 8 檔、LCD 顯示目前頻率，按送出時比對檔位 |
| `CFG,SYNC` | `<旋鈕目標>,<拉桿目標>` | `CFG,SYNC,3,6` | 刻度 1–8，兩個不同。旋鈕目標顯示在 VR 門上，拉桿目標顯示在實體炸彈 LCD（見 4.6 的刻度換算） |
| `CFG,WIRES` | `<正確線號>` | `CFG,WIRES,2` | 1–5，線由左到右是紅、黃、綠、藍、白。由序號最後一位查拔線表得到（例：序號 4827 → 7 → 黃 = 2）；VR 出口房間的拔線表是固定的 |
| `MAP` | `<寬>,<高>,<格子>` | `MAP,4,3,..T.1..T...E` | 密室地圖，見下方說明 |
| `POS` | `<x>,<y>` | `POS,0,2` | 平台位置；開局送一次，之後每移動一格送一次 |

`MAP` 的格子：

- 由最上面一列開始、每列由左到右排成一串，共 `寬 × 高` 個字元。上面的範例是 4×3 的地圖：

  ```
  . . T .
  1 . . T
  . . . E
  ```

- 字元：`.` 空格、`T` 陷阱（浮空尖刺球，整場常駐在這一格，照設計的軌跡晃動；晃動範圍限制在自己這一格，碰不到出口 `E` 和線索格；平台可以直接移進去，見 4.5）、`1`～`9` 線索（數字對應 VR 牆上的第幾則線索：`1` 按鈕規則、`2` 摩斯碼規則）、`E` 出口（同步鎖門前的格子；平台要停在這格才會進入 `SYNC`，見 3.1）。
- 地圖固定 8×8，`E` 只有一個。起點不寫進 `MAP`，用 `POS` 送，起點一定是空格 `.`（不會是尖刺球、線索或出口）；目前的生成方式（`rpi-server/crossdefuse/mapgen.py`）是起點在最下面一列、出口在最上面一列，各自隨機選一行。
- 座標：`x` 由左往右 0 ～ 寬−1，`y` 由上往下 0 ～ 高−1。點矩陣的第 0 列就是地圖的 `y = 0`；實際裝在炸彈盒上的方向，由 Arduino 韌體自己轉換。
- 協定保留寬、高欄位（最大都是 8，點矩陣大小），以後要改大小不用改格式。8×8 時整行是 `MAP,8,8,` 加 64 個字元，共 72 個字元。
- 樹莓派產生地圖後用 BFS 檢查，保證從起點到 `E`、到每個線索都有不經過尖刺球的路線，而且不經過尖刺球的路一定比最短路長（最短路上一定有尖刺球：要冒著被撞到的風險抄捷徑，還是繞遠路，兩人要討論），不合格就重抽。

Arduino 的點矩陣顯示（MAX7219 的亮度是整片共用的，所以只能用閃法區分）：

| 格子 | 閃法 |
|---|---|
| 平台 | 恆亮 |
| `T` 尖刺球 | 慢閃，約 1 Hz（亮 500 ms、滅 500 ms） |
| `1`～`9` 線索 | 快閃，約 4 Hz（亮 125 ms、滅 125 ms） |
| `E` 出口 | 雙閃，每秒一輪：亮 150 ms、滅 150 ms、亮 150 ms、滅 550 ms |

平台和其他東西在同一格時以平台為準（恆亮）；平台停在尖刺球格時也一樣。

### 4.3 遊戲流程（樹莓派發出）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `GAME_START` | RPi → PC / Arduino | `<秒數>` | `GAME_START,300` | 開始倒數，階段進入 `EXPLORE` |
| `STAGE` | RPi → PC / Arduino | `<階段>` | `STAGE,SYNC` | 階段改變時立刻送出（見 3.1） |
| `STATE` | RPi → PC / Arduino | `<剩餘秒數>,<失誤數>,<solved_mask>,<階段>,<平台x>,<平台y>` | `STATE,287,1,1,EXPLORE,3,5` | 週期性廣播完整狀態：PC 每 200 ms、Arduino 每 1 s。握手後就開始送，`IDLE`、`OVER` 也照送（見下方） |
| `STRIKE` | RPi → Arduino | `<失誤數>` | `STRIKE,2` | 即時通知失誤：蜂鳴器響、失誤燈多亮一顆 |
| `GAME_OVER` | RPi → PC / Arduino | `<WIN／LOSE>,<原因>` | `GAME_OVER,LOSE,WIRE` | 遊戲結束，階段進入 `OVER`。原因：`DEFUSED`（拆彈鑰匙轉到 ON；結尾關掉時是拔對線）、`TIME`（倒數歸零）、`STRIKES`（失誤滿 3 次）、`WIRE`（拔錯線） |

- **開局前（`IDLE`）的 `STATE`**：握手後就開始廣播，格式不變：`STATE,<這局設定的秒數>,0,0,IDLE,0,0`（例 `STATE,300,0,0,IDLE,0,0`）。
  - 剩餘秒數送這局設定的長度（`config.yaml` 的 `game.time_limit_sec`），開局前 TM1637 和 VR 就顯示 05:00；送 0 看起來會像時間已經到了。
  - 失誤數、`solved_mask` 送 0。
  - 平台座標在 `IDLE` 沒有意義，固定送 `0,0`（Arduino 只收 0–7，不能送 `-1`）。接收端在 `IDLE` 不要畫平台。
  - `IDLE`、`OVER` 也一直送，是因為 Unity 用 `STATE` 判斷連線還在（4.1）。
- `STATE` 是完整快照：`STAGE`、`POS` 這些 UDP 封包掉了，下一個 `STATE` 也會補上正確的階段和平台位置。
- v0.3 的 `TRAP`（尖刺球挑戰開始）在 v0.4 已刪除，尖刺球的動作完全由 Unity 自己播（見 4.5）。Arduino 解析 `TRAP` 的程式已在 PR #32（④）刪除，收到 `TRAP` 會回 `ERR`（樹莓派不會送）。
- PC 端以 `STATE` 中失誤數的增加觸發手把震動。
- `SYNC` 時，樹莓派每次送 `STATE` 給 PC，後面接著送一次最新的 `POT`（見 4.6）。
- UDP 上的 `GAME_OVER` 連送 3 次，接收端重複收到要忽略。
- `GAME_OVER` 之後 `STATE` 照常廣播，一直送到下一局的 `GAME_START`（或 `RESET` 回到 `IDLE`）：剩餘秒數停在結束時的值，階段是 `OVER`。

**Unity 漏收 `GAME_OVER` 時怎麼補抓勝負**（3 次都掉時，`STATE` 只看得出遊戲結束、看不出輸贏）：

1. Unity 記住這一局有沒有收到 `GAME_OVER`。`RESET` 回到 `IDLE` 時，以及新的一局開始時清掉：收到 `GAME_START`，或 `GAME_START` 掉了、但收到的 `STATE` 階段已經變成 `EXPLORE` 以後。
2. 收到的 `STATE` 階段是 `OVER`、但這局還沒收到 `GAME_OVER`：送 `HELLO`。之後每秒最多再送一次，直到收到 `GAME_OVER`。
3. 樹莓派在 `OVER` 收到 `HELLO`，會在補送的最後加上 `GAME_OVER`（見 4.1）。

勝負與原因不放進 `STATE`：`STATE` 的欄位數是固定的（Arduino 解析時會檢查欄位數，多一個欄位就回 `ERR`），而且 Serial 不會掉包，只有 UDP 那段需要補抓。

### 4.4 模組事件（回報給樹莓派）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `SOLVED` | Arduino／PC → RPi | `<seq>,<模組或事件>` | `SOLVED,12,BUTTON` | 模組解除，或 `UNLOCK`、`FINAL` 事件（3.2） |
| `FAIL` | Arduino／PC → RPi | `<seq>,<模組或事件>` | `FAIL,13,MORSE` | 操作錯誤，或 `TRAP`（被尖刺球撞到） |
| `ACK` | RPi → 發送方 | `<seq>` | `ACK,12` | 已收到事件（或 Unity 的 `START`／`RESET` 指令，見 4.8） |

樹莓派收到後怎麼處理：

| 事件 | 結果 |
|---|---|
| `SOLVED` `BUTTON`／`MORSE` | 記入 `solved_mask`；啟用的都解除、而且平台停在 `E` 時進入 `SYNC`（見 3.1） |
| `FAIL` `BUTTON`／`MORSE` | 失誤 +1（送 `STRIKE`）；滿 3 次 `GAME_OVER,LOSE,STRIKES` |
| `SOLVED` `WIRES` | 記入 `solved_mask`。結尾開啟：進入 `UNLOCK`（VR 拉桿解鎖）；結尾關掉（`features.finale: false`）：直接 `GAME_OVER,WIN,DEFUSED` |
| `FAIL` `WIRES` | 拔錯線直接爆炸：`GAME_OVER,LOSE,WIRE` |
| `FAIL` `TRAP`（PC） | 只在 `EXPLORE` 才算（見 4.5）：失誤 +1（送 `STRIKE`）；滿 3 次 `GAME_OVER,LOSE,STRIKES`。平台不退回、不送 `POS`。不在 `EXPLORE`，或距離上一次算失誤的 `FAIL,TRAP` 還不到 `trap.cooldown_ms`（預設 2000 ms）：只回 `ACK`，不算失誤 |
| `SOLVED` `UNLOCK`（PC） | 只在 `UNLOCK` 階段才算：進入 `FINAL`（Arduino 打開蓋子） |
| `SOLVED` `FINAL`（Arduino） | 只在 `FINAL` 階段才算：`GAME_OVER,WIN,DEFUSED` |
| 從不對的那一端送來，或表裡沒有的組合 | 只回 `ACK`、不處理。例如 PC 送 `SOLVED,WIRES`、Arduino 送 `FAIL,TRAP`、任何一端送 `SOLVED,SYNC`（同步鎖由樹莓派判，沒有人送） |

`seq` 是發送端自己遞增的編號：

- 樹莓派**依來源分開**記錄已處理過的 `seq`；重複收到時只回 `ACK`，不重複計算（否則一次失誤可能被算成兩次）。**開新局（`START`、`GAME_START`）時不清**這份紀錄。Arduino 的紀錄在收到 Arduino 的 `HELLO` 時清；PC 的紀錄不因 `HELLO` 清（見 4.1 和下面 Unity 的 `seq`）。
- Arduino 走 USB Serial，不會掉包，不用重送，但為了格式一致一樣帶 `seq`。
- Unity 的 `SOLVED`、`FAIL`、`START`、`RESET` 共用同一組遞增的 `seq`：**每次啟動時從當下的 Unix 時間（毫秒）開始**，之後每送一個新的事件或指令加 1（重送沿用同一個），用 64-bit 整數（C# 的 `long`）。開新局、`RESET` 都不歸零，Unity 重開後的 `seq` 也一定比重開前大，所以樹莓派不用因為 PC 的 `HELLO` 清紀錄。例：`FAIL,1795680000123,TRAP`（第 5 節的時序圖為了好讀，PC 的 `seq` 從 1 開始寫）。
- **`seq` 靠各台電腦的時鐘**：樹莓派記住的「這局 `START` 的 `seq`」在伺服器重開前都不會清（PC 的 `HELLO` 也不清）。所以同一次伺服器執行中，送 `START` 的只用 Unity，**不要再用另一台電腦、或不加 `--remote` 的 `tools/fake_unity.py` 送 `START`**：另一台電腦的時鐘可能比較快，比 Unity 晚啟動的 `fake_unity` 編號也比較大，用它開過一局之後，Unity 送的 `START`（還有 `SOLVED`、`FAIL`、`RESET`）`seq` 比較小，會被當成舊的只回 `ACK`。測試時要用 `fake_unity` 開局，加 `--remote` 送 `DEBUG,START`（伺服器加 `--debug`，不會改到「這局 `START` 的 `seq`」）；真的混用了，重開伺服器就好。
- **上一局的事件晚到**：樹莓派記住開這局的那個 `START` 的 `seq`。之後 PC 送來的 `SOLVED`、`FAIL`、`RESET`、`START` 只要 `seq` 比它小，就是上一局（或更早）送的，只回 `ACK`、不處理（見 4.8）。樹莓派剛開機、還沒開過局時沒有這個值，就不比。
- Unity 走 UDP（`FAIL,<seq>,TRAP`、`SOLVED,<seq>,UNLOCK`、`START,<seq>`、`RESET,<seq>`）：200 ms 內沒收到 `ACK` 就重送同一個 `seq`，最多 3 次。

### 4.5 平台移動

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `DIR` | Arduino → RPi | `<方向>` | `DIR,UP` | 實體玩家按下方向鈕時送出 |
| `KW` | MAX78000 → RPi | `<方向>,<信心值>` | `KW,UP,92` | 選做：語音辨識結果，信心值 0–100 |

- 方向一律是 `UP` / `DOWN` / `LEFT` / `RIGHT`，以點矩陣的上下左右為準。
- 樹莓派判斷能不能移動（`mapgen.move()`）：
  - 只在 `EXPLORE` 階段；平台正在移動時（`config.yaml` 的 `move_time_ms`，預設 1000 ms），忽略新的方向。
  - 會超出地圖（撞牆）：不動、不算失誤、不送任何訊息。
  - 其他：更新位置，送 `POS` 給 PC 和 Arduino。
- 可以停在線索格，不會觸發任何事。停在出口格 `E` 是進入 `SYNC` 的條件之一（見 3.1）。

**尖刺球**（v0.4 取代 v0.3 的「尖刺球挑戰」）：

- 尖刺球整場常駐在 `T` 格，照 VR 端設計的軌跡晃動（目前先做一種）。晃動範圍限制在自己那一格，碰不到出口 `E` 和線索格。尖刺球的位置和軌跡不經過協定，由 Unity 自己播。
- 平台移進 `T` 格跟移進一般格子一樣：照常送 `POS`，不凍結、不鎖方向鈕，沒有其他訊息。平台也可以停在 `T` 格。
- Unity 整場判斷尖刺球有沒有撞到 VR 玩家：撞到就送 `FAIL,<seq>,TRAP`（沒收到 `ACK` 照 4.4 重送），接著 VR 玩家無敵約 2 秒，這段時間再撞到也不送。無敵結束時還在尖刺球的範圍裡，就可能再被撞到。
- 樹莓派收到 `FAIL,<seq>,TRAP`（見 4.4 的表）：
  - 只在 `EXPLORE` 算；其他階段只回 `ACK`。
  - 距離上一次算失誤的 `FAIL,TRAP` 超過 `trap.cooldown_ms`（`config.yaml`，預設 2000 ms）才算：失誤 +1、送 `STRIKE` 給 Arduino。不到冷卻時間就只回 `ACK`。冷卻是保險，Unity 的無敵時間出錯時也不會一下扣兩次。新的一局開始時冷卻歸零。
  - 平台不退回、不送 `POS`。
- v0.3 的 `TRAP` 訊息和 `trap.challenge_ms`、`trap.grace_ms` 都已刪除。
- 樹莓派把 `DIR` 和信心值達門檻（門檻未定；MAX78000 語音控制沒有實作）的 `KW` 當成同一種方向輸入。要用哪一種由 `config.yaml` 的 `features.platform_input` 決定（`buttons` 或 `voice`），另一種來源的訊息直接忽略。
- VR 玩家在平台上用搖桿走動、轉視角，是 Unity 自己處理的，不經過樹莓派。

### 4.6 同步鎖

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `POT` | Arduino → RPi → PC | `<0–100>` | `POT,64` | 同步鎖旋鈕的位置，控制 VR 門鎖上的指針 |
| `LEVER` | PC → RPi → Arduino | `<0–100>` | `LEVER,30` | VR 拉桿的位置，Arduino 換算成 SG90 指針角度 |

- 只在 `SYNC` 階段送；其他階段收到 `POT`、`LEVER` 一律忽略。
- 摩斯碼用的旋鈕是另一顆，不經過協定（Arduino 自己讀、自己顯示在 LCD）。

**送法與掉包處理**：USB Serial 不會掉包，只有 PC ⇄ 樹莓派的 UDP 那兩段要定期重送。旋鈕或拉桿停住時，最後一包掉了也會在 200 ms 內補上。

| 段 | 介面 | 什麼時候送 |
|---|---|---|
| Arduino → 樹莓派（`POT`） | Serial | 進入 `SYNC` 時先送一次目前值，之後數值變化超過 2 才送；`SYNC` 中收到樹莓派的 `HELLO`（包括 4.1 每 2 秒的探測）也補送一次目前值 |
| 樹莓派 → PC（`POT`） | UDP | 收到 Arduino 的 `POT` 就立刻轉送；另外每次送 `STATE` 給 PC（每 200 ms）後，接著重送一次最新的 `POT`。「最新的 `POT`」是空的（還沒收到過、或剛清掉）就不送 |
| PC → 樹莓派（`LEVER`） | UDP | Unity 進入 `SYNC`（收到 `STAGE,SYNC`，或 `STATE` 的階段變成 `SYNC`）時先送一次目前值；之後數值變化超過 2 就立刻送，沒變化時每 200 ms 重送目前值 |
| 樹莓派 → Arduino（`LEVER`） | Serial | 只在數值和上次轉送的不同時才轉送；「上次轉送的值」是空的就一定轉送 |

- 連續數值只在乎最新值，所以不帶 `seq`、不用 `ACK`，靠定期重送補上。
- 樹莓派判定同步鎖時，用兩邊最後收到的數值。
- **快取什麼時候清**：樹莓派記的「上次轉送給 Arduino 的 `LEVER`」和「最新的 `POT`」，在**收到 Arduino 的 `HELLO`、開新局（`START`）、`RESET`** 時清掉。Arduino 重開後，Unity 下一次重送 `LEVER`（200 ms 內）就會轉過去，SG90 不會停在開機位置；新的一局也不會用到上一局的值。

**刻度換算**：VR 門鎖和實體 SG90 用同一套 0–9 刻度（每格 20°），`POT`／`LEVER` 傳 0–100 是為了解析度：

| 0–100 數值 | 指針角度 | 刻度 |
|---|---|---|
| `v` | `v × 1.8°` | `v × 9 / 100` |
| 0 | 0° | 0 |
| 50 | 90° | 4.5 |
| 100 | 180° | 9 |

- `CFG,SYNC` 的目標是整數刻度 1–8（避開兩端），換成 0–100 是 `目標 × 100 / 9`（例：刻度 6 → 66.7）。
- 樹莓派判定解除：旋鈕和拉桿都在各自目標的 ±0.5 格（±10°，約 ±5.6）以內，並且同時維持 1.5 秒，就把 `SYNC`（bit 2）記入 `solved_mask`，送 `STAGE,DEFUSE`。中途任一邊離開範圍，計時重來。容許誤差（`sync.tolerance_steps`）與維持時間（`sync.hold_ms`）寫在 `config.yaml`，試玩後調整。
- 沒對準不算失誤，只有倒數在跑。

### 4.7 LCD 與失誤燈（Arduino 自己組字，不另外傳文字）

16×2 LCD 的內容由 Arduino 依收到的訊息自己組，樹莓派不傳整行文字：

| 行 | 什麼時候 | 內容 | 資料來源 |
|---|---|---|---|
| 第 1 行 | `IDLE` | `CROSS DEFUSE` | `STAGE`／`STATE` |
| 第 1 行 | `EXPLORE` | `FREQ 3.545 MHz`（摩斯旋鈕目前選的頻率） | 摩斯旋鈕（本地） |
| 第 1 行 | `SYNC` | `LEVER TARGET 6` | `CFG,SYNC` 的拉桿目標 |
| 第 1 行 | `DEFUSE` | `PULL ONE WIRE` | `STAGE` |
| 第 1 行 | `UNLOCK` | `LEVER UNLOCKED` | `STAGE` |
| 第 1 行 | `FINAL` | `TURN THE KEY` | `STAGE` |
| 第 1 行 | `OVER` | `DEFUSED` 或 `BOOM` | `GAME_OVER` |
| 第 2 行 | 開局後 | `SERIAL 4827` | `CFG,SERIAL` |

失誤次數不放 LCD，看 3 顆獨立的失誤燈：依 `STRIKE`／`STATE` 的失誤數亮幾顆。

摩斯碼沒啟用（`MODULES` 沒有 bit 1）時，`EXPLORE` 第 1 行改顯示 `FIND THE CLUES`。

### 4.8 開局與重開（Unity → 樹莓派）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `START` | PC → RPi | `<seq>` | `START,1` | 開新的一局。只在 `IDLE`、`OVER` 接受 |
| `RESET` | PC → RPi | `<seq>` | `RESET,4` | 結束目前這局、回到 `IDLE`。任何階段都接受 |
| `ACK` | RPi → PC | `<seq>` | `ACK,1` | 已收到；指令被忽略時也一樣回 |

- 開局和重開都由 Unity 觸發（畫面上的選單或按鍵，怎麼操作由 VR 端決定）。實體炸彈沒有開局按鈕。
- 送法照 4.4：`seq` 和 Unity 的 `SOLVED`／`FAIL` 共用同一組遞增編號，每次啟動從當下的 Unix 毫秒開始、只增不減（開新局也不歸零）；200 ms 內沒收到 `ACK,<seq>` 就重送同一個 `seq`，最多 3 次。樹莓派依 `seq` 去重，開新局時不清 `seq` 紀錄。
- Unity 送出 `RESET` 或 `START` 之後，可以直接放棄上一局還在等 `ACK` 的事件（不用再重送）。就算它們晚到，樹莓派也會認出是上一局的（見下方 `RESET` 第 5 點）。
- **確認鑰匙和線都放回去**：這局有進到 `DEFUSE`（拔過線）或 `FINAL`（開過小門）的話（看 `STATE` 的 `solved_mask` 有沒有 `SYNC`（bit 2）就知道有沒有進過 `DEFUSE`，Unity 重開後也判斷得出來），Unity 在送 `RESET`（重設）和 `START`（再玩一局）之前，先在畫面提示操作者確認：拔掉的線已經插回去；有開過小門的話，鑰匙也已轉回 OFF、拔出來放回小門。操作者確認後才送。蓋子在回到 `IDLE` 或收到 `GAME_START` 時就會關上，鑰匙沒放回就會被關在外面；線沒插回去，下一局開局時 Arduino 只會在 LCD 提示。這局沒進到 `DEFUSE` 時不用提示。
- 樹莓派**一定回 `ACK`**：這個階段不接受、指令被忽略時也一樣，Unity 才不會一直重送。有沒有真的開局或重開，看後面收到的 `GAME_START`、`STAGE`、`STATE`。

**`START`**：

1. 在 `IDLE` 或 `OVER` 收到、而且 `seq` 比「這局 `START` 的 `seq`」大（還沒開過局就不比）：回 `ACK`，記住這個 `START` 的 `seq`（用來認出上一局晚到的事件），清掉 `LEVER`／`POT` 的快取（4.6），出新的一局（地圖、序號、各模組答案都重新隨機），照 4.2 的順序送給 PC 和 Arduino：`MODULES` → `CFG,SERIAL` → 各 `CFG` → `MAP` → `POS` → `GAME_START`，階段進入 `EXPLORE`。
2. 其他階段收到，或 `seq` 比「這局 `START` 的 `seq`」小（很久以前的 `START` 晚到）：只回 `ACK`，不做任何事。遊戲中要重來，先送 `RESET`。
3. Arduino 還沒連上也照樣開局；它連上送 `HELLO` 時，樹莓派會補送整局資料（4.1）。
4. Unity 送出 `START` 後，照 4.2 檢查開局資料有沒有收齊；`GAME_START` 掉了的話，`STATE` 的階段變成 `EXPLORE` 也代表開局了。

**`RESET`**：

1. 不在 `IDLE` 時收到：回 `ACK`，結束目前這局（停止倒數，清掉失誤、`solved_mask`、平台位置、同步鎖計時、尖刺球冷卻，以及 `LEVER`／`POT` 的快取，見 4.6）。**不送 `GAME_OVER`**（沒有勝負），改送：
   - `STAGE,IDLE` 給 PC 和 Arduino；
   - 接著馬上送一次 `STATE,<time_limit_sec>,0,0,IDLE,0,0`，之後照常廣播 `IDLE` 的 `STATE`（4.3）。
2. 已經在 `IDLE` 時收到：只回 `ACK`。
3. **Unity**：收到 `STAGE,IDLE`，或 `STAGE` 掉了、但收到的 `STATE` 階段變成 `IDLE`：回到開局前的畫面，清掉 4.2 的開局資料紀錄和 4.3「這局有沒有收到 `GAME_OVER`」的紀錄。
4. **Arduino**：收到 `STAGE,IDLE`（或 `STATE` 的階段是 `IDLE`）：回到開局前的樣子。LCD 和 TM1637 顯示開局前的畫面、點矩陣不畫、失誤燈依 `STATE` 熄掉、蜂鳴器停止、結尾的蓋子關回去（鑰匙要先轉回 OFF、拔出來放回小門），所有輸入忽略。這一局的模組狀態（已解除、`CFG`、地圖）等下一局的開局資料送來時覆蓋。
5. **上一局晚到的事件**（例如還在路上的 `FAIL`、重送的 `RESET`）：
   - 還在 `IDLE`（新的一局還沒開始）時到：照 3.1「不在目前階段的輸入一律忽略」，只回 `ACK`；重送的 `RESET` 在 `IDLE` 本來就只回 `ACK`。
   - 新的一局已經開始才到：`seq` 一定比這局 `START` 的 `seq` 小（Unity 的 `seq` 只增不減），樹莓派只回 `ACK`、不處理，不會算到新的一局（不會多一次失誤，也不會把新的一局 `RESET` 掉）。
   - 已經處理過的 `seq`（例如上一局 `START` 的重送）：`seq` 紀錄開新局時沒清，照 4.4 只回 `ACK`，不會再開一局。
   - 從來沒處理過、但比這局 `START` 還舊的 `START`（例如當時重送 3 次都卡住，操作者又按了一次）：照 `START` 第 2 點只回 `ACK`，不會在 `IDLE`／`OVER` 時自己開出一局。

## 5. 時序範例

```mermaid
sequenceDiagram
    participant PC as PC (Unity)
    participant RPi as 樹莓派
    participant ARD as Arduino
    PC->>RPi: HELLO
    RPi->>PC: ACK,HELLO
    RPi->>ARD: HELLO
    ARD->>RPi: ACK,HELLO
    loop IDLE：握手後就開始廣播（PC 每 200 ms／Arduino 每 1 s）
        RPi->>PC: STATE,300,0,0,IDLE,0,0
    end
    Note over PC: 操作者在 Unity 按開始（PC 的 seq 實際從啟動時的 Unix 毫秒開始，這裡為了好讀寫 1）
    PC->>RPi: START,1
    RPi->>PC: ACK,1
    Note over PC,ARD: 開局資料（PC 和 Arduino 都會收到）
    RPi->>ARD: MODULES,15
    RPi->>ARD: CFG,SERIAL,4827
    RPi->>ARD: CFG,BUTTON,HOLD,R,1 …（每個模組一行）
    RPi->>ARD: MAP,8,8,……
    RPi->>ARD: POS,0,7
    RPi->>ARD: GAME_START,300
    loop 每 200 ms（PC）／ 1 s（Arduino）
        RPi->>PC: STATE,287,0,0,EXPLORE,0,7
    end
    Note over PC,ARD: EXPLORE：移動平台、拆模組
    ARD->>RPi: DIR,UP
    RPi->>PC: POS,0,6
    RPi->>ARD: POS,0,6
    ARD->>RPi: DIR,RIGHT
    Note over RPi: (1,6) 是尖刺球格：跟一般格子一樣移進去
    RPi->>PC: POS,1,6
    RPi->>ARD: POS,1,6
    Note over PC: 尖刺球撞到 VR 玩家，之後無敵約 2 秒
    PC->>RPi: FAIL,2,TRAP
    RPi->>PC: ACK,2
    RPi->>ARD: STRIKE,1
    Note over RPi: 平台不退回，留在 (1,6)
    ARD->>RPi: SOLVED,1,BUTTON
    RPi->>ARD: ACK,1
    ARD->>RPi: SOLVED,2,MORSE
    RPi->>ARD: ACK,2
    Note over RPi: 模組都解除，但平台在 (1,6)、不在 E：留在 EXPLORE
    Note over PC,ARD: ……平台繼續移動，最後一步移進出口 E (2,0)
    ARD->>RPi: DIR,UP
    RPi->>PC: POS,2,0
    RPi->>ARD: POS,2,0
    Note over RPi: 移動時間結束、平台抵達 E：進入 SYNC
    Note over PC,ARD: SYNC：同步鎖
    RPi->>PC: STAGE,SYNC
    RPi->>ARD: STAGE,SYNC
    ARD->>RPi: POT,68
    RPi->>PC: POT,68
    PC->>RPi: LEVER,27
    RPi->>ARD: LEVER,27
    loop SYNC 期間每 200 ms
        RPi->>PC: STATE,201,1,3,SYNC,2,0
        RPi->>PC: POT,68（重送最新值）
        PC->>RPi: LEVER,27（沒變化也重送）
        Note over RPi: LEVER 沒變，不轉給 Arduino
    end
    Note over PC,ARD: DEFUSE：拔線
    RPi->>PC: STAGE,DEFUSE
    RPi->>ARD: STAGE,DEFUSE
    ARD->>RPi: SOLVED,3,WIRES
    RPi->>ARD: ACK,3
    Note over RPi: 結尾關掉時（features.finale: false）：這裡直接送 GAME_OVER,WIN,DEFUSED
    Note over PC,ARD: UNLOCK：VR 拉桿解鎖（結尾開啟時）
    RPi->>PC: STAGE,UNLOCK
    RPi->>ARD: STAGE,UNLOCK
    PC->>RPi: SOLVED,3,UNLOCK
    RPi->>PC: ACK,3
    Note over PC,ARD: FINAL：開蓋、拿出鑰匙轉到 ON
    RPi->>PC: STAGE,FINAL
    RPi->>ARD: STAGE,FINAL
    ARD->>RPi: SOLVED,4,FINAL
    RPi->>ARD: ACK,4
    RPi->>PC: GAME_OVER,WIN,DEFUSED
    RPi->>ARD: GAME_OVER,WIN,DEFUSED
    Note over PC,RPi: 萬一 PC 連 3 次 GAME_OVER 都沒收到
    RPi->>PC: STATE,95,1,15,OVER,2,0
    PC->>RPi: HELLO
    RPi->>PC: ACK,HELLO
    Note over PC,RPi: 補送整局資料、STAGE,OVER、STATE
    RPi->>PC: GAME_OVER,WIN,DEFUSED（連送 3 次）
    Note over PC,ARD: OVER 之後：Unity 送 START 再開一局，或送 RESET 回到 IDLE（RESET 任何階段都能送）
    PC->>RPi: RESET,4
    RPi->>PC: ACK,4
    RPi->>PC: STAGE,IDLE
    RPi->>ARD: STAGE,IDLE
    RPi->>PC: STATE,300,0,0,IDLE,0,0
    RPi->>ARD: STATE,300,0,0,IDLE,0,0
```

## 6. 待決定

- [x] 進入 `SYNC` 前平台要先停在出口格 `E`；`E` 在點矩陣上用雙閃（2026-11-19 定案，見 3.1、4.2）
- [ ] 起點與出口的位置：目前是最下列、最上列各隨機一行，要不要固定
- [ ] 同步鎖 ±0.5 格、1.5 秒，試玩後調整
- [ ] 尖刺球的軌跡與速度、VR 玩家的無敵時間（約 2 秒）、`trap.cooldown_ms`，VR 做出來試玩後調整
- [ ] 尖刺球之後要加大小、數量、軌跡的變化，而且要讓實體玩家從點矩陣看得出來時，再擴充 `MAP` 的字元（例如 `T` 以外再加幾種陷阱字元），點矩陣的閃法一起定
- [ ] 實體炸彈的蓋子怎麼做（伺服馬達直接推開小門，或當門閂、再用彈簧打開）；來不及做的備案：伺服馬達轉開一片擋板，鑰匙平常就放在擋板後面拿得到的地方，一樣只認 `FINAL` 中的 OFF→ON
- [ ] VR 出口拉桿放在哪裡、和同步鎖的拉桿是不是同一支
- [ ] 謎題規則表（`manuals/puzzle-rules.md`）裡標「討論」的項目
- [x] 開局、重開由 Unity 觸發：`START`、`RESET`（2026-11-20 定案，見 4.8）
- [ ] MAX78000 是否實作 `HELLO` 握手
- [ ] 語音辨識信心值門檻
- [ ] Unity 端如何設定樹莓派 IP（Inspector 欄位或設定檔）

## 7. 設計決定

| 決定 | 日期 | 理由 |
|---|---|---|
| 樹莓派出題、Arduino 判題（`BUTTON`、`MORSE`、`WIRES`）；`SYNC` 由樹莓派判 | 2026-11-18 | 按鈕要在倒數出現特定數字時放開，玩家看的是 Arduino 自己顯示的倒數，在 Arduino 判斷才不會有時間差；Serial 上只要傳結果，訊息少。同步鎖要同時看旋鈕和拉桿，兩個數值都會經過樹莓派，所以由它判斷。失誤與勝負仍由樹莓派記，維持唯一狀態來源。另一個做法是 Arduino 只回報原始事件、規則全寫在 Python，好改但訊息多，按鈕時機也會有誤差 |
| 階段由樹莓派用 `STAGE` 明確送出，並放進 `STATE` | 2026-11-18 | Unity 和 Arduino 不用各自從 `solved_mask` 推算流程，流程只寫在樹莓派一個地方；12/3 砍掉摩斯碼時只改樹莓派的設定，韌體和 Unity 都不用動。放進 `STATE` 是為了 UDP 掉包時能補上 |
| 點矩陣接 Arduino Mega，不接樹莓派 | 2026-11-18 | MAX7219 用 5V 供電時輸入高電位至少要 3.5V，樹莓派 GPIO 只有 3.3V（不在規格內）；Mega 腳位夠用，面板上的元件全部接同一塊板子；閃爍在 Arduino 本地計時；樹莓派完全不碰硬體，伺服器可以先在 PC 上開發測試 |
| `STATE` 帶完整快照（含階段與平台位置） | 2026-11-18 | `STAGE`、`POS` 走 UDP 可能掉包，下一個 `STATE` 會補上 |
| 地圖固定 8×8 | 2026-11-18 | 用滿點矩陣；協定保留寬高欄位，以後要改不用改格式 |
| 陷阱是固定在格子上的浮空尖刺球，平台可以移進去挑戰：鎖住約 3 秒讓 VR 玩家閃避，被碰到才算失誤並退回上一格，沒碰到就通過；撞牆不動也不算失誤 | 2026-11-18 | 平台載著 VR 玩家，「掉落地板」在 VR 裡不合理也不好做；尖刺球固定在格子上就不用同步位置。移進去是玩家自己決定冒險，VR 玩家閃避的動作讓虛實兩邊都有事做；有沒有碰到只有 Unity 知道，所以由 Unity 回報。鎖住幾秒是為了避免實體玩家連按方向鈕直接衝過去。**2026-11-20 改成常駐尖刺球，見下方** |
| 結尾：拔對線 → VR 拉桿解鎖 → VR 拉下拉桿 → 伺服馬達打開實體炸彈的蓋子 → 按下蓋子裡的拆彈按鈕才通關；倒數跑到按下按鈕為止 | 2026-11-18 | 結尾再做一次虛實接力（VR 的動作打開實體的蓋子），最後一下由實體玩家完成，比拔完線就結束更有收尾感；倒數不停，最後幾秒比較緊張。**2026-11-21 拆彈按鈕改成鑰匙開關，見下方** |
| 失誤次數用 3 顆獨立的失誤燈顯示；LCD 第 2 行只顯示序號 | 2026-11-18 | 一眼就看得出錯了幾次（像原作的失誤燈）；8×8 用滿點矩陣，LCD 也不用擠 |
| 同步鎖用 0–9 刻度，`POT`／`LEVER` 仍傳 0–100 | 2026-11-18 | 玩家看刻度溝通（「拉到 6」）比看 0–100 容易；傳輸保留 0–100 的解析度，換算公式固定在 4.6 |
| 按鈕依序號第一位決定短按（`TAP`）或長按（`HOLD`），模式由樹莓派算好放進 `CFG,BUTTON` | 2026-11-18 | 序號多一個用途，更像原作；規則只寫在樹莓派一處，Arduino 照模式判題就好 |
| Arduino 開機主動送 `HELLO` | 2026-11-18 | 遊戲中 Arduino 自己重開機（電壓掉下去）時序列埠不會斷，樹莓派只能靠 Arduino 主動通知，才能補送整局資料 |
| 進入 `SYNC` 要三個條件同時成立：啟用的模組都解除、平台在 `E`、平台沒有在移動；`E` 在點矩陣用雙閃 | 2026-11-19 | PR #7 review：模組先解完就切 `SYNC` 的話，平台會停在半路動不了；VR 玩家也要站在門前才拉得到拉桿。等移動結束才切，VR 畫面上平台已經到門前。`E` 不是尖刺球格，所以切換時不會有挑戰進行到一半。雙閃和尖刺球、線索、挑戰中的單純閃爍都分得出來。條件只在樹莓派判斷，Arduino 照收到的 `STAGE` 走，韌體不用改 |
| `SYNC` 的數值只在 UDP 那兩段定期重送：樹莓派每次送 `STATE` 後重送最新的 `POT`；Unity 的 `LEVER` 變化就送、沒變化每 200 ms 重送；Serial 那兩段照舊 | 2026-11-19 | PR #7 review：旋鈕或拉桿停住時，最後一包掉了，對方的指針會一直停在舊位置。Serial 不會掉包，只有 UDP 要補；連續數值只在乎最新值，所以用定期重送，不用 `seq`／`ACK`。Unity 變化時立刻送，是為了不讓實體 SG90 多等 200 ms。樹莓派只在數值改變時才轉給 Arduino，Serial 流量和原本一樣，Arduino 送 `POT`、收 `LEVER` 的方式都沒變 |
| `GAME_OVER` 掉包靠 `HELLO` 補送；`STATE` 格式不變，`OVER` 時照常廣播 | 2026-11-19 | PR #7 review：UDP 的 `GAME_OVER` 3 次都掉時，Unity 只知道結束、不知道勝負。另一個做法是把勝負和原因加進 `STATE`，但 Arduino 解析 `STATE` 時會檢查欄位數，加欄位就得改韌體；Serial 也不會掉包，沒必要。沿用 `HELLO` 補送，Arduino 在 `OVER` 時重開機也能一起拿到結果 |
| Unity 的 `HELLO` 1 秒沒收到 `ACK` 就重送；握手後任何階段超過 1 秒沒收到 `STATE` 也重送 `HELLO`；樹莓派握手後就一直廣播 `STATE`（`IDLE` 送 `STATE,<設定秒數>,0,0,IDLE,0,0`） | 2026-11-19 | repo 審查：`HELLO` 走 UDP，掉了樹莓派就不知道 PC 的位址；樹莓派中途重開也會忘記。把 `STATE` 當作心跳，Unity 不用另外的指令就能發現斷線。只在遊戲中檢查的話，開局前樹莓派重開就救不回來，所以 `IDLE` 也要送 `STATE`。格式不變；座標送 `0,0` 是因為 Arduino 只收 0–7；秒數送設定的長度，開局前顯示 05:00 比 00:00 合理 |
| Unity 在開局時檢查 `MODULES`、`CFG,SYNC`、`MAP`、`POS` 有沒有收齊，缺就送 `HELLO`；收到 `GAME_OVER` 時清掉紀錄 | 2026-11-19 | repo 審查：原本只補救了 `MAP`，`CFG,SYNC`、`MODULES` 掉了 Unity 不會發現。沿用 `HELLO` 補送，不用新指令。`GAME_START` 本身也可能掉，所以看到 `STATE` 已經開局也要檢查。在 `GAME_OVER` 清掉，下一局才不會拿上一局的資料充數 |
| 收到 `ERR` 只記 log、不回 `ERR` | 2026-11-19 | repo 審查：兩端都對 `ERR` 回 `ERR` 的話，原始內容有空欄位時會互相回好幾輪 |
| 被尖刺球碰到、退回上一格不算移進那一格，不會重新挑戰 | 2026-11-19 | 上一格可能也是尖刺球（剛挑戰成功、停在那裡）。退回是被動的，不是玩家選擇冒險；如果算新挑戰，一次被碰到可能接著再扣一次。**2026-11-20 起平台不再退回，這條不再適用** |
| 尖刺球整場常駐在陷阱格、照軌跡晃動，範圍限制在自己那一格；平台移進去跟一般格子一樣，不凍結、不鎖方向鈕；Unity 整場判斷撞擊，撞到送 `FAIL,TRAP`（失誤 1 次、平台不退回），之後 VR 玩家無敵約 2 秒；樹莓派只在 `EXPLORE` 算，`trap.cooldown_ms` 內再收到不算；刪除 `TRAP` 訊息 | 2026-11-20 | 原本的挑戰要凍結平台、鎖方向鈕、計時、退回上一格，三端都要同步一段狀態，規則多也容易出錯。改成常駐之後，樹莓派只要處理「被撞到＝失誤」，Unity 自己播軌跡、判斷碰撞，不需要同步訊息。VR 玩家整場都要注意身邊的尖刺球，閃避的時間比只有挑戰那 3 秒長。無敵時間避免一次碰撞連扣好幾次；樹莓派的冷卻是保險，Unity 那邊出錯也不會連扣。晃動範圍限制在自己那格，出口和線索格才安全，平台停在 `E` 等同步鎖時不會被撞。Arduino ① 解析 `TRAP` 的程式先留著，之後的分支再清（2026-11-26 PR #32 已刪除） |
| 結尾可以用 `features.finale` 關掉：拔對線直接 `GAME_OVER,WIN,DEFUSED`，不進 `UNLOCK`／`FINAL`；開發期間摩斯碼和結尾都關 | 2026-11-20 | 跟砍摩斯碼（`features.morse`）同一種做法：開關只在樹莓派，Unity 和 Arduino 照收到的 `STAGE`、`GAME_OVER` 走，不用改。結尾要等第 2 顆伺服馬達、蓋子機構和 Mega（Arduino ⑧ 只在 Mega 上做），開發期間先關掉，其他部分就能先完整玩一局；12/3 判斷點落後時也可以直接不做 |
| 開局、重開由 Unity 觸發：新增 `START,<seq>`（只在 `IDLE`、`OVER` 接受）和 `RESET,<seq>`（任何階段，結束這局、回到 `IDLE`），照 `SOLVED`／`FAIL` 帶 `seq`、等 `ACK`、重送；指令被忽略也回 `ACK`；`RESET` 送 `STAGE,IDLE` 加 `STATE`，不送 `GAME_OVER` | 2026-11-20 | demo 時操作者在 PC 前面，Unity 本來就有畫面可以做選單，實體炸彈不用再加按鈕。走 UDP 會掉包，所以照事件的方式帶 `seq`、等 `ACK`、重送；被忽略也回 `ACK`，Unity 才不會一直重送，結果看 `GAME_START`／`STAGE`／`STATE`。`RESET` 不是輸贏，所以不用 `GAME_OVER`；而且 Arduino 解析 `GAME_OVER` 時只認得 4 種原因，加一種就要改韌體。改送 `STAGE,IDLE` 加 `STATE`，現有韌體的 LCD 和 TM1637 就會回到開局前的畫面，`STAGE` 掉了也有 `STATE` 補上。只有 `IDLE`、`OVER` 能 `START`，避免遊戲中誤按就重開一局 |
| 結尾的拆彈按鈕改成鑰匙開關（保持型，只有 OFF 才拔得出鑰匙）：鑰匙關在小門裡，開蓋後插進面板的鑰匙孔轉到 ON 通關；只認 `FINAL` 中的 OFF→ON；每局結束鑰匙轉回 OFF、放回小門，`RESET` 才關蓋；LCD 顯示 `TURN THE KEY` | 2026-11-21 | 硬體對話提出：鑰匙要先從小門裡拿出來才能用，開蓋這一步有實際作用，比按鈕更有拆彈的感覺；保持型開關停在 ON 不會彈回，所以只認 OFF→ON 的變化，不看目前位置，上一局沒轉回去也不會一開蓋就通關。鑰匙要放回小門才能關蓋，所以關蓋放在 `RESET`（操作者確認過才送）。訊息格式不變，照舊 `SOLVED,<seq>,FINAL` |
| 上一局晚到的事件：樹莓派記住開這局的 `START` 的 `seq`，PC 之後送來的 `SOLVED`／`FAIL`／`RESET` 只要 `seq` 比它小就只回 `ACK`；Unity 的 `seq` 整段連線只增不減；`seq` 紀錄開新局時**不清**，只有收到 `HELLO` 才清 | 2026-11-21 | PR #14 review：`RESET` 之後 Unity 放棄重送上一局的事件，但已經在路上的 `FAIL` 或重送的 `RESET`，可能等新的一局開始才到，會被算成新一局的失誤，或把新的一局 `RESET` 掉。Unity 的 `seq` 只增不減，所以「比這局 `START` 小」就一定是上一局送的，不用加新欄位、訊息格式不變。開新局不清 `seq` 紀錄，是因為清掉之後，上一局已經處理過的 `START`、`RESET` 的重送晚到，會被當成新的指令再處理一次（例如 `RESET` 後才到的舊 `START` 重送又開了一局）。樹莓派 ② 目前收到 `GAME_START` 會清掉 `seq` 紀錄，照 v0.4 實作時要改成只在 `HELLO` 清。`HELLO` 還是要清，因為 Unity 重開後 `seq` 從頭算，不清的話它的事件都會被當成舊的。**同日稍後改成：PC 的 `HELLO` 不清，Unity 的 `seq` 從啟動時的 Unix 毫秒開始，見下方** |
| 這局有開過小門時，Unity 在 `RESET`（重設）和 `START`（再玩一局）之前先提示操作者確認鑰匙已轉回 OFF、放回小門 | 2026-11-21 | PR #14 review：從 `OVER` 直接再玩一局，Arduino 收到 `GAME_START` 也會關蓋，鑰匙沒放回就會被關在外面。操作者在 PC 前面，由 Unity 提示最直接；只在進過 `FINAL` 的局提示，平常開局不多一步。**同日稍後改成連拔掉的線一起提示，見下方** |
| PC 的 `HELLO` 不清 PC 的 `seq` 紀錄，也不清這局 `START` 的 `seq`；Unity 的 `seq` 每次啟動從當下的 Unix 毫秒開始、64-bit、只增不減；Arduino 的 `HELLO` 照舊清 Arduino 的紀錄 | 2026-11-21 | 協定全面檢查：Unity 送 `HELLO` 不只在重開時，超過 1 秒沒收到 `STATE`、開局資料沒收齊、漏收 `GAME_OVER` 都會送。如果每次都清，上一局晚到的事件防護就會失效，例如開新局時開局資料掉了一包，Unity 送 `HELLO`，這時才到的上一局 `FAIL,TRAP` 會被算成新一局的失誤，而開局剛好就是上一局事件最可能晚到的時候。原本要清，是怕 Unity 重開後 `seq` 從頭算；改成從啟動時的 Unix 毫秒開始，重開後的 `seq` 一定比重開前大，就不用清。毫秒數超過 32-bit，所以用 64-bit；訊息格式不變，一行最長也遠低於 95 字元。Arduino 走 Serial 不會有晚到的事件，重開後 `seq` 從頭算，所以照舊在 `HELLO` 清 |
| 樹莓派的「上次轉送給 Arduino 的 `LEVER`」和「最新的 `POT`」在收到 Arduino 的 `HELLO`、開新局、`RESET` 時清掉 | 2026-11-21 | 協定全面檢查：`LEVER` 沒變就不轉給 Arduino，如果 `SYNC` 中 Mega 重開、拉桿剛好停著不動，Unity 一直重送同一個值，樹莓派就一直不轉，SG90 會停在開機位置；開新局、`RESET` 後拉桿剛好在同一個值也一樣。清掉快取後，Unity 下一次重送（200 ms 內）就會轉過去；`POT` 一起清，新的一局才不會先送出上一局的值 |
| `START` 也套用「`seq` 比這局 `START` 小就不處理」；起點一定是空格；v0.4 定案 | 2026-11-21 | 定案前最後檢查：`START` 如果重送 3 次都卡在網路上、操作者又按了一次，舊的那包很晚才到時，若剛好在 `IDLE`／`OVER`，會自己開出一局；套用同一條比較規則就能擋掉，規則也比較一致。起點如果是尖刺球格，一開局 VR 玩家就站在尖刺球裡，所以寫明起點一定是空格。訊息格式不變 |
| 每局結束除了鑰匙，也要把拔掉的線插回去；Unity 在 `RESET`／`START` 前的提示改成：進過 `DEFUSE` 的局都提示插回線，進過 `FINAL` 的局再加上鑰匙 | 2026-11-21 | 協定全面檢查：只要玩到 `DEFUSE` 就一定拔過一條線（拔對拔錯都是），下一局開局時 Arduino 只會在 LCD 提示、不會擋下開局；由 Unity 在送指令前一起提醒，操作者一次確認完 |
| 倒數中 Arduino 卡在開機程式：樹莓派握手後每 2 秒送 `HELLO` 探測，5 秒沒收到 `ACK,HELLO` 就停送、直接重新開序列埠；兩個數字寫成設定值；Arduino 韌體不改 | 2026-11-27 | 11/20 端到端實測發現：遊戲中 Mega 重開，樹莓派每 1 秒的 `STATE` 會讓開機程式一直收到資料、跳不回韌體，序列埠沒斷，樹莓派察覺不到，demo 時電壓不穩就可能整台停住。11/27 Arduino 對話實驗：每 1 秒 `STATE` 會卡、停送約 10 秒才恢復；每 2 秒一行 `HELLO` 4 次都沒卡；拔插 USB 很快恢復。所以用 Arduino 本來就會回的 `HELLO` 當探測，不用加新訊息、韌體不用改；卡住時重新開埠（等於拔插 USB）比等它自己恢復快很多。另一個做法是 Arduino 定期送心跳，要改韌體，也一樣要樹莓派判斷，所以不採用。只認 `ACK,HELLO`，是因為卡在開機程式時可能收到不成行的位元組 |

## 變更紀錄

| 版本 | 日期 | 內容 |
|---|---|---|
| v0.5 | 2026-11-27 | 倒數中 Arduino 卡在開機程式的偵測與恢復：樹莓派握手後每 2 秒對 Arduino 送 `HELLO` 探測，5 秒沒收到 `ACK,HELLO` 就停送、重新開序列埠，補送整局；倒數照走、不算失誤；建議設定 `serial.arduino.probe_interval_sec`、`probe_timeout_sec`（4.1、4.6、第 7 節）；Arduino 的 `TRAP` 解析已刪除，收到回 `ERR`（4.3、第 7 節）；補充 `seq` 靠電腦時鐘，同一次伺服器執行中不要混用另一台電腦或不加 `--remote` 的 `fake_unity` 送 `START`（4.4）；檔頭。訊息格式不變 |
| v0.4 | 2026-11-21 | **定案**。定案前最後檢查：修正 3.1 指錯的參照（「其他規則」第 2 條）；`START` 也套用「`seq` 比這局 `START` 小就不處理」、開新局時清 `LEVER`／`POT` 快取（4.4、4.8）；起點一定是空格、`E` 只有一個（4.2）；Unity 用 `solved_mask` 的 bit 2 判斷這局進過 `DEFUSE`（4.8）；MAX78000 有實作握手時也要處理 `ACK,HELLO`（第 2 節）。訊息格式不變 |
| v0.4 | 2026-11-21 | 協定全面檢查：PC 的 `HELLO` 不再清 PC 的 `seq` 紀錄和這局 `START` 的 `seq`，Unity 的 `seq` 改成每次啟動從 Unix 毫秒開始、64-bit（4.1、4.4、4.8）；`LEVER`／`POT` 快取在 Arduino 的 `HELLO`、開新局、`RESET` 時清掉（4.1、4.6、4.8）；事件從不對的一端送來只回 `ACK`（4.4）；同步鎖解除記入 `solved_mask` bit 2（4.6）；LCD 補 `IDLE` 的 `CROSS DEFUSE`（4.7）；UDP 一個封包一行（第 2 節）；每局結束也要把拔掉的線插回去，Unity 的提示一起改（3.1、4.8）；檔頭日期；第 5、7 節。訊息格式不變 |
| v0.4 | 2026-11-21 | 依 PR #14 review：上一局晚到的事件用「這局 `START` 的 `seq`」認出來、只回 `ACK`；Unity 的 `seq` 整段連線只增不減，開新局時不清 `seq` 紀錄（只有 `HELLO` 才清）；Unity 送出 `RESET`／`START` 後可以放棄上一局的事件；有開過小門的局，Unity 在 `RESET`／`START` 前先提示確認鑰匙已放回（4.1、4.4、4.8、第 7 節）。訊息格式不變 |
| v0.4 | 2026-11-21 | 第 3 節模組表的按鈕改成實際零件（φ25 紅色蘑菇頭按鈕＋燈條）。訊息格式不變 |
| v0.4 | 2026-11-21 | 結尾的拆彈按鈕改成鑰匙開關：只認 `FINAL` 中的 OFF→ON，`FINAL` 以外轉鑰匙忽略；每局結束鑰匙轉回 OFF、放回小門，`RESET` 才關蓋；LCD 第 1 行 `PRESS THE BUTTON` 改成 `TURN THE KEY`（第 1 節、3.1、3.2、4.3、4.7、4.8、第 5、6、7 節）。訊息格式不變 |
| v0.4 | 2026-11-20 | 開局與重開由 Unity 觸發：新增 `START,<seq>`、`RESET,<seq>`（4.8）；`RESET` 送 `STAGE,IDLE` 和 `STATE` 回到 `IDLE`，不送 `GAME_OVER`（3.1、3.2、4.2、4.3、4.4、第 5、6、7 節） |
| v0.4 | 2026-11-20 | 結尾開關：`features.finale: false` 時拔對線直接 `GAME_OVER,WIN,DEFUSED`，不進 `UNLOCK`／`FINAL`；開發期間摩斯碼和結尾都關（第 3 節、3.1、3.2、4.3、4.4、第 5、7 節） |
| v0.4 | 2026-11-20 | 尖刺球改版：整場常駐、照軌跡晃動（範圍限制在自己那格）；平台移進陷阱格不凍結、不鎖方向鈕；刪除 `TRAP` 訊息與 `trap.challenge_ms`、`trap.grace_ms`；Unity 整場判斷撞擊送 `FAIL,TRAP`，失誤 1 次、平台不退回、VR 玩家無敵約 2 秒；樹莓派只在 `EXPLORE` 算、加 `trap.cooldown_ms`（預設 2000）；點矩陣拿掉挑戰中的 8 Hz（3.1、3.2、4.2、4.3、4.4、4.5、第 5、6、7 節） |
| v0.3 | 2026-11-19 | 依 repo 審查補充 Unity 那段 UDP 的補救規則：`HELLO` 沒收到 `ACK` 重送、超過 1 秒沒收到 `STATE` 重送 `HELLO`（4.1）；開局資料收齊檢查（4.2）；`IDLE` 也廣播 `STATE`、座標送 `0,0`（4.3）；收到 `ERR` 不回 `ERR`（第 2 節）；時序圖補上 `IDLE` 的 `STATE`。訊息格式都沒變，Arduino 韌體不用改 |
| v0.3 | 2026-11-19 | 依 PR #7 review 修改：進入 `SYNC` 要平台停在 `E`（3.1），`E` 在點矩陣用雙閃（4.2）；`OVER` 時 `STATE` 照常廣播，Unity 漏收 `GAME_OVER` 時用 `HELLO` 補抓（4.1、4.3）；`SYNC` 的 `POT`／`LEVER` 在 UDP 段定期重送（4.6）；被尖刺球碰到、退回上一格不算新挑戰（4.5）；時序圖補上抵達 `E`、`SYNC` 重送與補抓 `GAME_OVER`。訊息格式都沒變，Arduino 韌體不用改 |
| v0.3 | 2026-11-18 | 改成新玩法：模組改為 `BUTTON`、`MORSE`、`SYNC`、`WIRES`；新增階段（`STAGE`，並放進 `STATE`）、地圖（`MAP`，8×8）、平台位置（`POS`）、尖刺球挑戰（`TRAP` 帶挑戰時間、Unity 回報 `FAIL,TRAP`、碰到退回上一格）、結尾（`UNLOCK`、`FINAL` 階段、VR 拉桿、開蓋、拆彈按鈕）、炸彈序號（`CFG,SERIAL`）、各模組 `CFG` 格式（依謎題規則初稿；`CFG,BUTTON` 帶短按／長按模式）、同步鎖 0–9 刻度、LCD 與失誤燈、`GAME_OVER` 原因；`DIR` 從選做改成核心；Arduino 開機主動送 `HELLO`，遊戲中收到 `HELLO` 時重送整局資料；點矩陣改接 Arduino；刪除 `MAZE_DOT` 與 v0.2 的 VR 模組 |
| v0.2 | 2026-11-12 | 標出核心／選做模組；新增 `MODULES`（選做模組開關）與 `DIR`（按鈕版迷宮方向輸入） |
| v0.1 | 2026-11-11 | 初稿 |
