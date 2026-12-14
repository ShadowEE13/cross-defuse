# arduino/：實體炸彈韌體

實體炸彈上的所有元件（點矩陣、倒數、LCD、失誤燈、方向鈕、大按鈕、旋鈕、兩顆伺服馬達、拔線、蜂鳴器、結尾的拆彈鑰匙開關）都接在 Arduino 上。Arduino 只負責讀輸入、驅動顯示，並依樹莓派給的答案判題；遊戲狀態一律以樹莓派為準（[protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 第 1 節）。

Arduino IDE 規定草稿碼的資料夾名稱必須和 `.ino` 檔名相同，所以主程式是 `bomb_firmware/bomb_firmware.ino`，請不要改名。

## 現況（繳交版）

- 做好的模組：倒數＋LCD＋失誤燈＋蜂鳴器、方向鈕＋點矩陣、按鈕、同步鎖（旋鈕＋SG90 指針）、拔線、結尾（鑰匙盒門鎖＋拆彈鑰匙開關），全部接在一塊 Mega 2560 上。各模組在哪個 PR 做的見最後「開發順序」。
- **摩斯碼沒有實作**（12/8 決定砍掉）：沒有摩斯碼的程式、也沒有 `ENABLE_MORSE` 開關。樹莓派 demo 設定是 `features.morse: false`（送 `MODULES,13`），不會送 `CFG,MORSE`；韌體收到 `CFG,MORSE` 照協定解析、存起來，沒有模組使用。`pins.h` 裡 D12、D31、A0 是當初留給摩斯 LED、送出鈕、旋鈕的腳，現在不用。
- **`config.h` 的預設值就是 demo 設定**，燒錄前不用改：Mega 上所有模組都開、大按鈕常閉（`BIG_BUTTON_NC 1`）、RGB 共陽（`RGB_COMMON_ANODE 1`）、點矩陣方向 `MATRIX_ROTATION 1`、蜂鳴器最響頻率 2800 Hz、SG90 限速每秒 120°、門鎖限速每秒 90°、門鎖角度鎖住 90°／解鎖 0°。
- 測試：電腦上的主機測試 Mega 730 項、Uno 623 項全過（`bash arduino/tests/run.sh`）；實機壓力測試 `loop()` 最慢一輪 3188 µs（11/29 全部模組接上）、3372 µs（12/4 加音效後）、3552 µs（12/9 繳交版韌體），都在 5000 以下、沒有掉字。

## 環境

| 項目 | 版本 |
|---|---|
| 開發板 | Arduino Mega 2560（向實驗室借，11/20 起所有測試都在 Mega 上做）；Uno 的腳位留在 `pins.h`，還能用來單獨測模組 |
| Arduino IDE | 2.3.10 |
| Board package | Arduino AVR Boards 1.8.8 |

## 需要的 Library

用 Library Manager 安裝，**作者要對**（同名的 library 很多）。版本是實際燒錄用的版本。

| Library | 作者 | 版本 | 用途 | 哪一步開始用 |
|---|---|---|---|---|
| TM1637 | Avishay Orpaz | 1.2.0（要 1.2.0 以上：建構子才能傳 bit delay） | 七段顯示器倒數（`TM1637Display`） | ② 倒數 |
| LiquidCrystal I2C | Frank de Brabander | 1.1.2 | 16×2 LCD | ② 倒數 |
| LedControl | Eberhard Fahle | 1.0.6 | 8×8 點矩陣（MAX7219） | ③ 點矩陣 |
| Servo | Arduino（IDE 內建） | — | SG90 同步鎖指針、MG90S 鑰匙盒門鎖 | ④ 同步鎖 |

## 燒錄

1. 用 USB 把 Arduino 接到電腦
2. Arduino IDE 開啟 `bomb_firmware/bomb_firmware.ino`
3. 先裝好上表的 library（Servo 是 IDE 內建的，不用裝）。`config.h` 不用改：預設就是 demo 設定，Mega 上倒數（`ENABLE_COUNTDOWN`，也管蜂鳴器）、LCD（`ENABLE_LCD`）、失誤燈（`ENABLE_STRIKE_LEDS`）、方向鈕（`ENABLE_DPAD`）、點矩陣（`ENABLE_MATRIX`）、按鈕（`ENABLE_BUTTON`）、同步鎖（`ENABLE_SYNC`）、拔線（`ENABLE_WIRES`）、結尾（`ENABLE_FINALE`）全部打開。只想測其中幾個模組時把其他的 `ENABLE_XXX` 改成 `0`；零件還沒接也可以照樣燒，程式照常跑，只是沒有東西顯示
4. Tools → Board 選 **Arduino Mega or Mega 2560**（Uno 階段選 Arduino Uno），Port 選對應的序列埠
5. Upload
6. 燒錄完成後，把 USB 線改接到樹莓派（或在電腦上直接跑樹莓派伺服器：在 `rpi-server/` 裡 `python server.py --arduino COM5`）

## 不接樹莓派，用 Serial Monitor 測

Tools → Serial Monitor，右下角設 **115200 baud**、**Newline**。開啟時 Arduino 會重開，先印出 `HELLO`。手打指令試試：

```
HELLO                       → ACK,HELLO
STATE,300,0,0,IDLE,0,0
MODULES,13
CFG,SERIAL,4827
CFG,BUTTON,HOLD,R,1
MAP,8,8,...E.....T...T....T.........1T...T.........T.....T...T..........
POS,3,7
GAME_START,300
STATE,287,1,0,EXPLORE,3,7
DUMP                        → 印出 Arduino 目前存的狀態（除錯用，不在協定裡）
FOO                         → ERR,FOO
ERR,FOO                     → （沒有回應：收到 ERR 不回 ERR）
STAGE,IDLE                  → 回到開局前（Unity 送 RESET 時樹莓派送的，PROTOCOL 4.8）
```

開發板上的 LED（心跳燈）：`IDLE` 慢閃、遊戲中快閃、`OVER` 恆亮。

接了倒數模組、LCD 和失誤燈之後，照上面送完會看到：

- TM1637：每 2 秒（`TM1637_REFRESH_MS`）把 4 位數照原樣重寫一次（④）：它接在電源軌上，電壓掉一下或比 Mega 晚通電就會是空的，沒變的位數（例如分鐘）會一直暗著，重寫後最多 2 秒恢復。開機顯示 `----`；收到開局前的 `STATE,300,0,0,IDLE,0,0`（樹莓派握手後每秒送）就顯示 `05:00` 但不倒數；`GAME_START,300` 後開始倒數，`STATE` 會把它校正回樹莓派的秒數；倒數一直跑到 `FINAL`；倒數的滴答見下面「蜂鳴器音效」。
- 失誤燈：`STRIKE,1` 亮一顆（新亮的先快閃一下）；`GAME_OVER,LOSE,STRIKES` 時 3 顆一起閃。
- 蜂鳴器：見下面「蜂鳴器音效」（輸了倒數會閃）。
- LCD：第 1 行依階段顯示（`CROSS DEFUSE`、`FIND THE CLUES`、`LEVER TARGET 6`、`PULL ONE WIRE`、`LEVER UNLOCKED`、`TURN THE KEY`、`DEFUSED`／`BOOM`），第 2 行 `SERIAL 4827`（`IDLE` 時一律 `SERIAL ----`）。試 `STAGE,SYNC` 前先送 `CFG,SYNC,3,6`。
- 點矩陣（③）：`IDLE` 整片不亮；`GAME_START` 之後畫地圖：平台恆亮、尖刺球 `T` 慢閃（1 Hz）、線索 `1`～`9` 快閃（4 Hz；那個模組解開後就不亮：`1`＝按鈕，看樹莓派 `STATE` 的 `solved_mask`，最慢 1 秒；`2` 是摩斯碼的線索，未實作，樹莓派不會送）、出口 `E` 雙閃；`POS` 換平台位置；`STAGE,IDLE` 又整片關掉。
- 點矩陣自動恢復（④）：每 1 秒（`MATRIX_REFRESH_MS`）重送一次 MAX7219 的設定、重畫整片。電源軌比 Mega 晚通電、電源閃一下或接觸不良造成的整片全亮（卡在測試模式）、全暗，最多 1 秒自己恢復，不用重開 Mega；平常重送看不出來。線鬆了還是要插緊。
- 方向鈕（③）：只在 `EXPLORE` 送 `DIR,UP`／`DOWN`／`LEFT`／`RIGHT`，按一下送一次（按住不連發）；`IDLE`、`SYNC` 等階段按了沒反應。
- 按鈕模組（⑤）：見下面「按鈕模組單獨測」。
- 同步鎖（④）：見下面「同步鎖單獨測」。
- 拔線（⑥）：見下面「拔線單獨測」。
- 結尾（⑧）：見下面「結尾單獨測」。
- `STAGE,IDLE`（RESET）：LCD 回到 `CROSS DEFUSE`／`SERIAL ----`、TM1637 顯示下一個 `STATE` 的秒數、失誤燈依 `STATE` 熄掉、蜂鳴器馬上停、點矩陣整片關掉、方向鈕沒反應。
- LCD 不亮或亂碼：先轉 I2C 轉接板上的可變電阻調對比；還是不行就把 `config.h` 的 `LCD_I2C_ADDR` 從 `0x27` 改成 `0x3F`。
- LCD 換字時會看到字一個一個出來（整行大約 0.1 秒）：這是故意的，見下面「loop() 一輪的時間」。
- TM1637 亂碼或少段：把 `config.h` 的 `TM1637_BIT_DELAY_US` 從 10 調大（例如 20、50），再用 `DUMP` 確認 `loopmax_us`。

### 按鈕模組單獨測（⑤）

樹莓派開局就會送 `CFG,SERIAL`、`CFG,BUTTON`，所以接伺服器（`python server.py --arduino COM5 --seed 1`）就能測；不接樹莓派時用 Serial Monitor 手打下面這幾行。按鈕只在這些條件都成立時才算數：`EXPLORE`、`MODULES` 有啟用 `BUTTON`（bit 0）、收過 `CFG,BUTTON`、還沒解除。

```
MODULES,13                  → 啟用 BUTTON（13＝按鈕＋同步鎖＋拔線）
CFG,SERIAL,4827
CFG,BUTTON,TAP,B,4          → 短按題：按下 RGB LED 亮藍色，1 秒內放開 → SOLVED,<seq>,BUTTON
GAME_START,300
```

- RGB LED 只在按住時亮 `CFG,BUTTON` 的顏色：`R` 紅、`B` 藍、`Y` 黃（紅＋綠）、`W` 白（紅＋綠＋藍）。
- `TAP`：按住不到 1 秒（`BUTTON_LONG_MS`）放開 → `SOLVED,<seq>,BUTTON`；太久才放開 → `FAIL,<seq>,BUTTON`。
- `HOLD`：不到 1 秒就放開 → `FAIL`；按住超過 1 秒，放開那一刻 TM1637 顯示的四位數裡有答案的數字 → `SOLVED`，沒有 → `FAIL`。例如送 `CFG,BUTTON,HOLD,R,1`、`GAME_START,300` 後，再送 `STATE,252,0,0,EXPLORE,3,7` 跳到 `04:12`，長按到 `04:11` 放開就是 `SOLVED`；在 `04:59`、`04:58` 放開是 `FAIL`。
- 解除後 Arduino 自己鎖住（再按燈不亮、不送）；下一個 `GAME_START` 才解開。Arduino 重開後看 `STATE` 的 `solved_mask`（bit 0）鎖回去，例如 `STATE,280,0,1,EXPLORE,3,7`。
- 失誤（`FAIL`）之後可以再試；失誤數由樹莓派記（送 `STRIKE`），單獨測時不會變。
- 開局時就按著不算，要放開再按；按住時換階段、`STAGE,IDLE`、收到 `solved_mask`，這一下作廢、不送。
- `DUMP` 多兩個欄位：`btn=`（防彈跳後是不是按著，1＝按著）、`btnpin=`（腳位原始電位）。大按鈕是常閉接點（`config.h` 的 `BIG_BUTTON_NC 1`）：放著 `btnpin=0`、按下 `btnpin=1`；放著也一直是 1 就是線鬆了或斷了。換成常開按鈕（或在 Wokwi 上模擬）要把 `BIG_BUTTON_NC` 改成 0。
- RGB 是共陽 LED（長腳接 5V，腳位 LOW 才亮），`config.h` 的 `RGB_COMMON_ANODE` 預設 1。換成共陰 LED（長腳接 GND）要改成 0。

### 同步鎖單獨測（④）

同步鎖旋鈕（A1）和 SG90（D5）只在 `SYNC` 有作用。接伺服器時要按鈕解開、平台停在出口 `E` 才會進 `SYNC`；用 Serial Monitor 可以直接跳進去：

```
MODULES,13
CFG,SERIAL,4827
CFG,SYNC,3,6                → 旋鈕目標 3、拉桿目標 6（LCD 顯示的是第 2 個數字）
GAME_START,300
STAGE,SYNC                  → 馬上回一行 POT,<旋鈕現在的值>；LCD 第 1 行 LEVER TARGET 6
LEVER,0                     → SG90 指到刻度 0（0°）
LEVER,50                    → 刻度 4.5（90°）
LEVER,100                   → 刻度 9（180°）
LEVER,67                    → 刻度 6（120°）
STAGE,DEFUSE                → 解開了（樹莓派判的）：旋鈕不再送、SG90 停在原位、LCD 第 1 行 PULL ONE WIRE
STAGE,IDLE                  → SG90 回到刻度 0
```

- 旋鈕：進 `SYNC` 先送一次目前值，之後變化超過 2（`POT_SEND_DELTA`）才送 `POT,<0–100>`，轉得快時中間會送好幾行；兩行之間至少隔 20 ms（`POT_MIN_INTERVAL_MS`），旋鈕接觸不良、讀值亂跳時才不會塞滿 Serial。停下來的位置和最後送出的值最多差 2（樹莓派的容許誤差是 ±5.6，不影響判定）。樹莓派重新握手（`HELLO`）時也補送一次。
- 旋鈕轉的方向和 `POT` 變大的方向相反：`config.h` 的 `SYNC_POT_REVERSE` 改 1（或對調旋鈕兩端的 5V、GND）。
- SG90：刻度 = 值 × 9 / 100（每格 20°）。只在 `SYNC` 跟著 `LEVER` 轉，其他階段收到 `LEVER` 不動（PROTOCOL 4.6）；開機、回到 `IDLE`、收到 `GAME_START` 時回到刻度 0；解開（`DEFUSE`）或結束（`OVER`）時停在最後的位置。
- **SG90 限速（12/8）**：每秒最多轉 120°（`SYNC_SERVO_DEG_PER_S`；一格 20° 約 0.17 秒、刻度 0→9 約 1.5 秒），`LEVER` 只改目標，指針平順追過去。VR 拉桿被快速來回拉時指針不會跟著甩（12/4 甩動的瞬間電流讓樹莓派斷電重開）。改 0＝不限速（舊的行為）。
- SG90 轉到位置 1 秒後（`SYNC_SERVO_HOLD_MS`）停送脈波，要轉時再送：不會一直嗡嗡叫（脈波超過它的轉動範圍、頂到底時最明顯）、不吃電源軌的電流（TM1637、點矩陣也在電源軌上），收 Serial 時也不會跟著抖。指針靠齒輪的摩擦停在原位。要一直送就把 `SYNC_SERVO_HOLD_MS` 改 0。
- 對準和解除都由樹莓派判，樹莓派不送 `SOLVED,SYNC`；Arduino 照 `STAGE,DEFUSE`（或 `STATE` 帶來的階段）走。
- `DUMP` 多三個欄位：`pot=`（旋鈕現在的值 0–100；不在 `SYNC` 也會更新，可以拿來查線）、`servo=`（SG90 的目標，也就是最後照著轉的 `LEVER`；限速時指針會晚一點才到；`-1`＝還沒寫過）、`pulse=`（1＝正在送脈波，0＝停下來 1 秒後停送）。
- SG90 的紅、棕線接電源軌的 5V／GND（不要接 Mega 的 5V，見 hardware/README.md），橘線接 D5。

#### SG90 校正（指針對不準刻度貼紙時）

在 `SYNC` 送 `LEVER,0` 和 `LEVER,100`，指針應該指到刻度 0 和 9：

- 兩端差一點：調 `config.h` 的 `SYNC_SERVO_US_0`（刻度 0 的脈波寬度，預設 2400 µs）和 `SYNC_SERVO_US_9`（刻度 9，預設 544 µs；12/9 實機指針方向相反，兩個數字已對調），一次改 20–50 µs，重燒再看。保持在 500–2500 之間，太超過 SG90 會頂到底、一直嗡嗡叫。
- 方向相反（`LEVER` 變大，指針往刻度 0 轉）：把這兩個數字對調。
- 整個偏一格：把舵臂拔起來轉一齒再裝回去，讓 `LEVER,0` 剛好指到刻度 0。

### 拔線單獨測（⑥）

5 條線由左到右 1–5＝紅、黃、綠、藍、白，一端接腳位、一端接 GND：插著＝LOW、拔掉＝HIGH。**只在 `DEFUSE` 算數**，而且只認這局第一條被拔掉的線：

```
MODULES,13
CFG,SERIAL,4827
CFG,WIRES,2                 → 答案是第 2 條（黃）
GAME_START,300              → 有線沒插的話，LCD 第 1 行顯示 PLUG IN <顏色>，插好就恢復
STAGE,DEFUSE                → LCD 第 1 行 PULL ONE WIRE
（拔黃線）                  → SOLVED,<seq>,WIRES；拔別條 → FAIL,<seq>,WIRES
```

- 送出之後這局就鎖住，再拔別條也不送（樹莓派收到拔錯就 `GAME_OVER,LOSE,WIRE`；拔對就進 `UNLOCK`，結尾關著時直接 `GAME_OVER,WIN,DEFUSED`）。下一個 `GAME_START` 或回到 `IDLE` 才解開。
- 「被拔掉」是插著 → 拔掉的那一下（防彈跳 50 ms，`WIRE_DEBOUNCE_MS`）。進 `DEFUSE` 前就沒插的線不算；插回去再拔就算。`EXPLORE`、`SYNC` 時拔線一律忽略。
- 開局檢查（PROTOCOL 3.1）：`EXPLORE` 時有線沒插好，LCD 第 1 行改成 `PLUG IN RG` 這樣（沒插的線的顏色：R 紅、Y 黃、G 綠、B 藍、W 白），插好就換回原本的內容；不回報樹莓派。
- `DUMP` 多一個欄位：`wires=11111`（線 1–5，1＝插著、0＝拔掉），可以拿來查哪條線接觸不良。
- 線要插緊：`DEFUSE` 時接觸不良超過 50 ms 就會當成拔掉（拔錯就爆炸）。

### 結尾單獨測（⑧）

樹莓派的 demo 設定 `features.finale: true`：拔對線後進 `UNLOCK` → VR 玩家把出口拉桿（同步鎖那支）往自己拉下 → `FINAL`。Arduino 這邊：

- **鑰匙盒門鎖**（MG90S，D4）：平常鎖住；進 `FINAL` 時解鎖並響一聲（`UNLOCK` 時也響一聲），玩家自己掀門拿出鑰匙。回到 `IDLE`（RESET）或收到 `GAME_START` 時上鎖，**上鎖前門要先關好**（Unity 在 RESET／START 前會提示操作者把鑰匙轉回 OFF、放回鑰匙盒）。`OVER` 時保持原樣。限速每秒 90°（`KEYBOX_SERVO_DEG_PER_S`，90° 約 1 秒）慢慢轉、起動電流小；開機等 0.6 秒（`KEYBOX_BOOT_DELAY_MS`）才轉，不和同步鎖 SG90 同時起動。轉到位置 0.8 秒後停送脈波（`KEYBOX_SERVO_HOLD_MS`），門沒關好時不會一直頂著。
- **拆彈鑰匙開關**（主面板，D35，保持型）：只認 `FINAL` 中從 OFF 轉到 ON 的那一下 → `SOLVED,<seq>,FINAL`（送一次就鎖住）。進 `FINAL` 時已經在 ON 要先轉回 OFF；`FINAL` 以外轉鑰匙一律忽略。ON＝接通＝LOW，接點剛好相反時 `config.h` 的 `FINAL_KEY_INVERT` 改 1。

```
MODULES,13
GAME_START,300              → 門鎖上鎖
STAGE,UNLOCK                → 響一聲；LCD 第 1 行 LEVER UNLOCKED
STAGE,FINAL                 → 門鎖解鎖、響一聲；LCD 第 1 行 TURN THE KEY
（鑰匙 OFF → ON）           → SOLVED,<seq>,FINAL
STAGE,IDLE                  → 門鎖上鎖
```

- `DUMP` 多兩個欄位：`key=`（1＝ON、0＝OFF）、`keybox=`（`L` 鎖住、`U` 解鎖；後面的 `+` 表示正在送脈波，`-` 表示已經停送）。
- **門鎖角度**（硬體 12/8 定：鎖住＝舵臂朝左伸進門勾、解鎖＝轉 90° 朝後）：`config.h` 的 `KEYBOX_LOCKED_DEG` 90、`KEYBOX_UNLOCKED_DEG` 0。裝法：
  1. 舵臂先不要裝，MG90S 接好、開機：0.6 秒後轉到鎖住的角度（90°）。
  2. 這時把舵臂朝左裝上（伸進門勾的方向）。
  3. 送 `STAGE,FINAL`：舵臂應該轉 90° 朝後（約 1 秒）。轉成朝前的話把 `KEYBOX_UNLOCKED_DEG` 改 180 重燒。
  4. 送 `STAGE,IDLE`：轉回朝左、伸進門勾。舵臂頂到門勾、嗡嗡叫就把 `KEYBOX_LOCKED_DEG` 往解鎖那邊調 5–10°，留一點空隙。
  5. 等 `DUMP` 顯示 `keybox=L-`（已經停送脈波）再用手拉門：拉不開才算數（停送後是靠齒輪擋住）。拉得開、舵臂被扳回去的話把 `KEYBOX_SERVO_HOLD_MS` 改 0（一直送脈波，代價是可能輕微嗡嗡叫）。

### 蜂鳴器音效（⑧ 調整）

原則：好事＝上升音、壞事＝下降或刺耳（高低交替）、中性回饋＝很短的喀。音高以蜂鳴器最響的頻率為中心：

1. **先量蜂鳴器最響的頻率**：Arduino IDE 打開 `arduino/tools/buzzer_sweep` 資料夾燒進 Mega（蜂鳴器照常接 D11），Serial Monitor（115200、Newline）打 `a` 粗掃，記下最響的那一段，再打那一段（例如 `2000 3000`）細掃，最後打單一頻率加 `+`／`-` 確認。
2. 把 `config.h` 的 `BUZZER_PEAK_HZ` 改成量到的數字（12/3 實測 2800），重燒 `bomb_firmware`，所有音效跟著移。

| 什麼時候 | 音效 | 優先序 |
|---|---|---|
| 拆彈成功／爆炸 | 上升琶音／高音快速下滑加顫動、再低音顫動 | 6 |
| 失誤 `STRIKE` | 低高交替（刺耳）；第 2 次起更快、更多下 | 5 |
| 開局 `GAME_START` | 三短一長 | 4 |
| 按鈕 Arduino 自己送 `SOLVED` | 兩音上升 | 4 |
| 進 `SYNC` | 上升兩次（提示） | 4 |
| 進 `DEFUSE` | 三音上升（成功）＋高音短兩下（提示去拔線） | 4 |
| 進 `UNLOCK`、`FINAL` | 兩音上升 | 4 |
| 倒數剩 60 秒／30 秒 | 警告兩聲／三聲 | 4 |
| 同步鎖兩邊都在 ±0.5 格內 | 每 0.25 秒（`SYNC_ALIGN_TICK_MS`）一聲、音高漸升（最高到 `BUZZER_PEAK_HZ`）；離開就停（1.5 秒由樹莓派判） | 3 |
| 倒數滴答（分段在 `config.h`） | 300–121 秒每 5 秒；120–61 每 2 秒；60 警告；59–31 每秒；30 警告；29–11 每秒；10–6 每 0.5 秒；5–1 每 0.25 秒。11 秒以上都是同一聲，10 秒以下換成比較高、比較長的一聲 | 1 |

- 優先序大的可以打斷小的，小的不能打斷大的（直接不播）。倒數滴答優先序最低：被打斷的那一聲跳過，下一聲照原本的節奏（以換秒的時間為準）。
- `STATE` 把秒數往回校正 1 秒時，同一秒不重播；往回超過 1 秒當成重新對時。
- 平台移動不播聲音（按方向鈕本身就有回饋）。
- 12/3 實測後拿掉「很輕的滴答」（太短、破音）和「29–11 秒音高漸升」（破音），改成同一聲。
- 只用 `tone()`，不佔慢輸出的機會。音色在 `sound.cpp` 的 `soundNote()` 改。

### 點矩陣方向

地圖的 `(0, 0)` 是左上角，`y` 往下。點矩陣模組裝到盒子上的方向不一定一樣，先用下面這串確認（Serial Monitor 一行一行送）：

```
MAP,8,8,E...............................................................
POS,7,7
GAME_START,300
```

應該看到：**左上角**的出口雙閃、**右下角**的平台恆亮。方向不對就改 `config.h`：`MATRIX_ROTATION`（0／1／2／3＝順時針轉 0°／90°／180°／270°），轉完左右還是相反就把 `MATRIX_FLIP` 改成 1。

### 壓力測試：`tools/serial_burst.py`

照樹莓派補送整局資料的樣子，連續送一大串指令（預設每行之間不留空檔，比樹莓派還密），同時讓階段在 `EXPLORE`／`SYNC` 之間切換、平台一直移動，逼 LCD、點矩陣、TM1637 一直重寫；最後送 `DUMP`，檢查沒有掉字、沒有 `ERR`、`loopmax_us` 在 5000 以下。

```bash
# 先關掉 Serial Monitor；需要 pyserial（在 rpi-server 的 .venv 裡跑就有）
python arduino/tools/serial_burst.py COM5                  # Windows
python arduino/tools/serial_burst.py /dev/ttyACM0          # 樹莓派（要先 sudo systemctl stop cross-defuse 停掉伺服器）
python arduino/tools/serial_burst.py COM5 --seconds 30     # 跑久一點
```

開序列埠時 Arduino 會重開機，所以量到的是這次開機以來最慢的一輪。

### loop() 一輪的時間（DUMP 的 `loopmax_us`）

Arduino 的硬體接收緩衝只有 64 bytes，115200 baud 每 ms 進約 11.5 個字元，所以樹莓派連續送資料時（開局資料、補送整局，一次 200 多 bytes），`loop()` 每一輪都要在約 5.5 ms 內回來讀，不然後面的字元會被丟掉（症狀：點矩陣沒地圖、少一行 `CFG`、回 `ERR` 一行亂掉的字）。LCD（I2C，送一個字約 1.5 ms）和 TM1637（bit-bang）是最慢的，所以：

- 兩個都只寫有變的地方；一輪 `loop()` 只給一次「慢的輸出」機會（`modules.h` 的 `slowOutputTake()`）：TM1637 一次寫一位數、LCD 一次最多 `LCD_BYTES_PER_SLOT`（1）個位元組，剩下的下一輪再寫。
- 正在收一行（收到一半，或緩衝裡還有字元）時，這一輪不做慢的輸出，先把資料收完。
- `DUMP` 會印出 `loopmax_us=`：上次 `DUMP` 之後最慢的一輪花了幾 µs（印完歸零，`DUMP` 自己那一輪不算）。接上 LCD、TM1637 後，跑一局再 `DUMP`，**要在 5000 以下**。
- 點矩陣（③）也照這個做法：有變的列一輪最多寫 `MATRIX_ROWS_PER_SLOT`（4）列（一列約 0.25 ms），算一次慢的輸出；排在倒數之後、LCD 之前。每 1 秒重送設定（④，5 個暫存器約 1.2 ms）也是一次慢的輸出，整片重畫留到下一次。
- 同步鎖（④）不佔慢的輸出：讀旋鈕（`analogRead` 約 0.1 ms）、改 SG90 的角度（只改計時器的設定值）都很快。
- TM1637 每 2 秒重寫 4 位數（④）也照平常的做法：一輪一位、走慢的輸出。
- ⑦ 全部模組一起接之前把最慢的一輪壓低（11/27 ⑥ 實測 4476 µs，離 5000 太近）：LCD 一輪 2 個位元組改 1 個（約 3 ms → 1.5 ms）、點矩陣一輪最多 4 列（約 2 ms → 1 ms）、TM1637 bit delay 20 改 10 µs（寫一位數約 3 ms → 1.7 ms）。代價是 LCD 整行換字慢一倍（約 0.1–0.2 秒）、點矩陣整片重畫分兩輪，看不出來。
- 實機用 `tools/serial_burst.py` 量（見上面「壓力測試」）。
- 電腦上的測試會模擬這件事：照 115200 baud 的速度送一大串資料、假的 LCD／TM1637 照估計值花時間，檢查接收緩衝沒有滿過、`loopmax_us` 在 5000 以下。

## 程式結構

| 檔案 | 說明 |
|---|---|
| `bomb_firmware.ino` | `setup()`／`loop()`：收 Serial、交給 `game_state`、呼叫各模組 |
| `config.h` | 模組開關（`ENABLE_XXX`）、時間參數、零件設定（RGB 共陽／共陰、LCD 位址、點矩陣亮度、方向與重送間隔、SG90 的脈波寬度、同步鎖旋鈕方向、兩顆伺服馬達的限速、門鎖角度、蜂鳴器頻率）；預設值就是 demo 設定 |
| `pins.h` | 所有腳位，分 Mega 與 Uno 兩組；Uno 同時開到共用腳位的模組會編譯失敗並說明原因 |
| `protocol.h/.cpp` | 收行（緩衝 96 bytes，超過 95 字元整行丟掉）、拆逗號、送 `HELLO`／`ERR`／`SOLVED`／`FAIL`／`DIR`／`POT` |
| `game_state.h/.cpp` | 解析樹莓派送來的每一種指令，存成全域的 `G`（階段、倒數、失誤、序號、各模組的 `CFG`、地圖、平台位置），格式錯或不認得就回 `ERR`（舊協定的 `TRAP` 在 ④ 刪掉了，收到也回 `ERR`；`CFG,MORSE` 照格式解析、存起來，沒有模組用） |
| `input.h/.cpp` | `DebouncedInput`（按鈕、拔線、鑰匙開關防彈跳；`invert` 給常閉按鈕用）、`Knob`（旋鈕平滑、0–100） |
| `modules.h/.cpp` | 各模組的 `begin()`／`update(now)` 接在這裡（心跳燈、方向鈕、按鈕、同步鎖、拔線、結尾、倒數、點矩陣、LCD、失誤燈）；慢的輸出一輪一次（`slowOutputTake()`） |
| `strike_leds.h/.cpp` | ② 3 顆失誤燈（`ENABLE_STRIKE_LEDS`） |
| `countdown.h/.cpp` | ② TM1637 倒數（只寫有變的位數，一輪一位）、依事件放音效（`ENABLE_COUNTDOWN`） |
| `sound.h/.cpp` | 無源蜂鳴器的非阻塞音效：每個音效由 `soundNote()` 算出第幾個音，以 `BUZZER_PEAK_HZ` 為中心；優先序見 `sound.h`（⑧ 調整，見上面「蜂鳴器音效」） |
| `lcd_panel.h/.cpp` | ② 16×2 LCD 兩行內容（第 2 行只有序號），只寫有變的字、一輪最多 `LCD_BYTES_PER_SLOT`（1）個位元組（`ENABLE_LCD`） |
| `panel_text.h/.cpp` | 顯示內容的計算（秒數 → MM:SS、倒數裡有沒有某個數字、LCD 兩行文字），沒有硬體，可以在電腦上測 |
| `dpad.h/.cpp` | ③ 4 顆方向鈕 → `DIR`（只在 `EXPLORE`、按一下送一次）（`ENABLE_DPAD`） |
| `button.h/.cpp` | ⑤ 大按鈕（常閉，`BIG_BUTTON_NC`）＋RGB LED：照 `CFG,BUTTON` 判 TAP／HOLD，送 `SOLVED`／`FAIL,BUTTON`；解除後自己鎖住（`ENABLE_BUTTON`） |
| `finale.h/.cpp` | ⑧ 結尾：鑰匙盒門鎖（`FINAL` 解鎖、`IDLE`／`GAME_START` 上鎖）、拆彈鑰匙只認 `FINAL` 中 OFF→ON → `SOLVED,FINAL`（`ENABLE_FINALE`） |
| `quiet_servo.h/.cpp` | 伺服馬達共用：限速追目標、先寫位置再 attach、轉到位置後停送脈波、開機錯開（同步鎖 SG90、鑰匙盒門鎖 MG90S） |
| `wires.h/.cpp` | ⑥ 拔線：`DEFUSE` 時第一條被拔掉的線判 `SOLVED`／`FAIL,WIRES`，之後鎖住；`EXPLORE` 時沒插好的線給 LCD 提示（`ENABLE_WIRES`） |
| `sync_lock.h/.cpp` | ④ 同步鎖：旋鈕 → `POT`（只在 `SYNC`、變化超過 2 才送）、`LEVER` → SG90 指針（`ENABLE_SYNC`） |
| `matrix.h/.cpp` | ③ 點矩陣（MAX7219）：只寫有變的列，走慢的輸出；④ 每 1 秒重送設定、重畫整片（斷電後自動恢復）（`ENABLE_MATRIX`） |
| `matrix_frame.h/.cpp` | ③ 點矩陣的畫面計算（地圖、平台、閃法、`IDLE` 不畫、方向轉換），沒有硬體，可以在電腦上測 |
| `../tools/serial_burst.py` | 實機壓力測試（見上面「壓力測試」） |
| `../tools/buzzer_sweep/` | 蜂鳴器掃頻的獨立小程式（找最響的頻率，填 `BUZZER_PEAK_HZ`） |
| `../tools/boot_probe.py` | Mega 卡在開機程式的驗證實驗：一直送資料時按 RESET 會不會卡住、停送後多久恢復（`python arduino/tools/boot_probe.py COM15`；`--line HELLO --interval 2` 模擬每 2 秒送 HELLO 探測） |

### 加一個模組的方式

1. 新增 `xxx.h`／`xxx.cpp`，提供 `xxxBegin()` 和 `xxxUpdate(uint32_t now)`。
2. `xxxUpdate()` 裡讀 `G` 的欄位、看 `G.events`（這一輪剛收到的訊息，例如 `EV_STAGE`、`EV_STRIKE`、`EV_MAP`）決定要做什麼；要回報就呼叫 `proto::sendSolved(MOD_NAME_BUTTON)` 等函式。**不要改 `G`**，狀態只有樹莓派能改。
3. 在 `modules.cpp` 用 `#if ENABLE_XXX` 把兩個函式接上。
   一次要好幾毫秒的輸出，先 `slowOutputTake()` 拿到這一輪的機會、只做一小段（見上面「loop() 一輪的時間」）。
4. 在 `config.h` 打開 `ENABLE_XXX`，腳位寫進 `pins.h`（Mega、Uno 兩組都要寫）。

## 腳位

接線表（含供電）見 [hardware/README.md](../hardware/README.md)。程式裡以 `pins.h` 為準，兩邊要一致。

| 功能 | Mega | Mega 上的位置 | Uno（測試用） |
|---|---|---|---|
| TM1637 CLK／DIO | D2／D3 | 上方 D0–D7 | D2／D3 |
| 鑰匙盒門鎖伺服馬達（結尾，MG90S） | D4 | 上方 D0–D7 | 不支援 |
| SG90 訊號（同步鎖） | D5 | 上方 D0–D7 | D9 |
| RGB 紅／綠／藍 | D8／D9／D10 | 上方 D8–D13 | D5／D6／D7（和方向鈕共用） |
| 蜂鳴器（無源） | D11 | 上方 D8–D13 | D4 |
| （保留）摩斯 LED | D12 | 上方 D8–D13 | — |
| LCD SDA／SCL | D20／D21 | 上方 D14–D21 | A4／A5 |
| 方向鈕 上／下／左／右 | D23／D25／D27／D29 | 雙排針・單數排 | D5／D6／D7／D8 |
| （保留）摩斯送出鈕 | D31 | 雙排針・單數排 | — |
| 大按鈕 | D33 | 雙排針・單數排 | D12 |
| 拆彈鑰匙開關（結尾） | D35 | 雙排針・單數排 | 不支援 |
| 點矩陣 DIN／CS／CLK | D49／D51／D53 | 雙排針・單數排 | D11／D10／D13 |
| 拔線 1–5（紅黃綠藍白） | D22／D24／D26／D28／D30 | 雙排針・雙數排 | D5–D8、A3（和方向鈕共用） |
| 失誤燈 1／2／3 | D32／D34／D36 | 雙排針・雙數排 | A2／A3／D12（和大按鈕、拔線共用） |
| 同步鎖旋鈕 | A1 | 類比 | A1 |
| （保留）摩斯旋鈕 | A0 | 類比 | — |

「（保留）」的三支是摩斯碼的腳（未實作，韌體不用；`pins.h` 只留註解）。Mega 的腳位 11/22 改成「一個模組排在同一排、連續的位置」，用單排排線一次插好：尾端雙排針是雙數腳一排、單數腳一排，最上面兩支 5V、最下面兩支 GND。GND 的走法（哪些接電源軌、哪些接 Mega）見 hardware/README.md。

- 按鈕（含鑰匙開關）、拔線都用 `INPUT_PULLUP`：按鈕另一腳接 GND，按下＝LOW；拔線一端接腳位、一端接 GND，插著＝LOW、拔掉＝HIGH。大按鈕是常閉接點，放著＝LOW、按下＝HIGH，韌體用 `BIG_BUTTON_NC 1` 反過來。
- RGB 只用開／關：紅、藍、黃（紅＋綠）、白（紅＋綠＋藍），不需要 PWM 腳。RGB 是共陽：長腳接 5V，三色各串 220 Ω 接 D8–10，腳位 LOW 才亮（`RGB_COMMON_ANODE 1`）。
- Uno 可以一起開：倒數＋LCD＋失誤燈＋方向鈕＋點矩陣＋同步鎖；按鈕模組、拔線要另外測（共用腳位）；結尾（鑰匙盒門鎖＋拆彈鑰匙開關）只在 Mega 或 Wokwi 上做。`ENABLE_BUTTON`、`ENABLE_WIRES` 在 Uno 上預設是 0；要在 Uno 上測按鈕或拔線（一次一個），改 1 並把 `ENABLE_DPAD`、`ENABLE_STRIKE_LEDS` 改 0。

## 用 Wokwi 模擬（零件到手前）

`wokwi/diagram.json` 已經把 Mega 和所有面板元件照 `pins.h` 接好（點矩陣、方向鈕都有，方向鈕可以用鍵盤方向鍵按），可以在網頁或 VS Code 上模擬，做法見 [wokwi/README.md](wokwi/README.md)。

## 在電腦上跑測試（選用）

協定解析、防彈跳、倒數／LCD／點矩陣的顯示內容、方向鈕、按鈕判題、同步鎖（`POT`、SG90）、拔線、結尾（門鎖、鑰匙）、伺服馬達限速、蜂鳴器音效、點矩陣斷電後的恢復和 `loop()` 時間可以不接板子、在電腦上用 g++ 測（Linux、WSL 或 MSYS2）。同一份測試會用 Mega 和 Uno 的腳位各編一次，現在是 Mega 730 項、Uno 623 項，最後一行要是 `0 failed`：

```bash
bash arduino/tests/run.sh      # 在 repo 根目錄執行
```

`tests/mock/Arduino.h` 是假的 Arduino 函式庫，只在測試時用，燒錄不會用到。

## 開發注意

- `loop()` 裡不要用 `delay()`，否則會漏收指令、按鈕判斷會卡住；計時用 `millis()`。
- 不要用 `String`（Uno 只有 2 KB RAM，會碎片化）；固定字串用 `F("...")`、比對用 `PSTR("...")`。
- 兩顆伺服馬達（同步鎖、鑰匙盒門鎖）、點矩陣和 TM1637 從行動電源的 5V（電源軌）供電，不要接 Arduino 的 5V；電源軌 GND 只用一條線接 Mega。開機時先把線接好再開行動電源。
- 沒開的模組的伺服馬達訊號線，韌體開機時會拉 LOW（`ENABLE_FINALE 0` 時的 D4、`ENABLE_SYNC 0` 時的 D5）：浮空的話伺服馬達會收到雜訊亂轉。④ 之前的韌體沒有這一步，燒舊版時先拔掉伺服馬達的訊號線。
- Mega 的 LCD I2C 線是 D20（SDA）／D21（SCL）；Uno 是 A4／A5。

## 開發順序

README 和程式註解裡的 ②–⑧ 是開發的步驟編號（照這個順序做，所以 ⑤ 在 ④ 前面）。每一步一條分支、一個 PR：

| 步驟 | 分支 | 內容 | PR |
|---|---|---|---|
| ① | `feature/hw-firmware-base` | 架構：收行、解析、`G`、模組介面、主機測試、Wokwi | #8 |
| ② | `feature/hw-countdown` | TM1637 倒數、蜂鳴器、LCD、失誤燈；慢的輸出一輪一段 | #12 |
| ③ | `feature/hw-dpad-matrix` | 方向鈕 → `DIR`、點矩陣地圖；Mega 腳位改單排排線 | #18 |
| ⑤ | `feature/hw-button` | 大按鈕（常閉）＋RGB LED、TAP／HOLD 判題 | #26 |
| ④ | `feature/hw-sync` | 同步鎖旋鈕 → `POT`、`LEVER` → SG90；點矩陣斷電自動恢復 | #32 |
| ⑥ | `feature/hw-wires` | 拔線、開局缺線提示；`tools/boot_probe.py` | #34 |
| ⑦ | `feature/hw-mega` | 全部模組接上 Mega，壓低 `loop()` 最慢一輪 | #37 |
| ⑧ | `feature/hw-finale` | 結尾（鑰匙盒門鎖、拆彈鑰匙）、蜂鳴器音效、伺服馬達限速、解開的線索不亮 | #44 |
| （⑨） | — | 摩斯碼：12/8 砍掉，沒有實作 | — |
