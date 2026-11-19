# arduino/：實體炸彈韌體

實體炸彈上的所有元件（點矩陣、倒數、LCD、失誤燈、方向鈕、大按鈕、旋鈕、兩顆伺服馬達、拔線、蜂鳴器、結尾的拆彈按鈕）都接在 Arduino 上。Arduino 只負責讀輸入、驅動顯示，並依樹莓派給的答案判題；遊戲狀態一律以樹莓派為準（[protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 第 1 節）。

Arduino IDE 規定草稿碼的資料夾名稱必須和 `.ino` 檔名相同，所以主程式是 `bomb_firmware/bomb_firmware.ino`，請不要改名。

## 環境

| 項目 | 版本 |
|---|---|
| 開發板 | Arduino Mega 2560（最終版，向實驗室借）；Mega 到手前用 Arduino Uno R3 分模組測試 |
| Arduino IDE | 2.3.10 |
| Board package | Arduino AVR Boards（TODO：填版本，Boards Manager 裡看） |

## 需要的 Library

用 Library Manager 安裝，**作者要對**（同名的 library 很多）。版本裝好後填進來。

| Library | 作者 | 版本 | 用途 | 哪一步開始用 |
|---|---|---|---|---|
| TM1637 | Avishay Orpaz | TODO | 七段顯示器倒數（`TM1637Display`） | ② 倒數 |
| LiquidCrystal I2C | Frank de Brabander | TODO | 16×2 LCD | ② 倒數 |
| LedControl | Eberhard Fahle | TODO | 8×8 點矩陣（MAX7219） | ③ 點矩陣 |
| Servo | Arduino（內建） | — | SG90 同步鎖指針 | ④ 同步鎖 |

## 燒錄

1. 用 USB 把 Arduino 接到電腦
2. Arduino IDE 開啟 `bomb_firmware/bomb_firmware.ino`
3. 在 `config.h` 打開這次要測的模組（`ENABLE_XXX` 改成 `1`）
4. Tools → Board 選 **Arduino Mega or Mega 2560**（Uno 階段選 Arduino Uno），Port 選對應的序列埠
5. Upload
6. 燒錄完成後，把 USB 線改接到樹莓派（或在電腦上直接跑樹莓派伺服器：`python server.py --arduino COM5`）

## 不接樹莓派，用 Serial Monitor 測

Tools → Serial Monitor，右下角設 **115200 baud**、**Newline**。開啟時 Arduino 會重開，先印出 `HELLO`。手打指令試試：

```
HELLO                       → ACK,HELLO
MODULES,15
CFG,SERIAL,4827
CFG,BUTTON,HOLD,R,1
MAP,8,8,...E.....T...T....T.........1T...T.........T..2..T...T..........
POS,3,7
GAME_START,300
STATE,287,1,0,EXPLORE,3,7
DUMP                        → 印出 Arduino 目前存的狀態（除錯用，不在協定裡）
FOO                         → ERR,FOO
```

開發板上的 LED（心跳燈）：`IDLE` 慢閃、遊戲中快閃、`OVER` 恆亮。

## 程式結構

| 檔案 | 說明 |
|---|---|
| `bomb_firmware.ino` | `setup()`／`loop()`：收 Serial、交給 `game_state`、呼叫各模組 |
| `config.h` | 模組開關（`ENABLE_XXX`）、時間參數、零件設定（RGB 共陽／共陰、LCD 位址、點矩陣亮度） |
| `pins.h` | 所有腳位，分 Mega 與 Uno 兩組；Uno 同時開到共用腳位的模組會編譯失敗並說明原因 |
| `protocol.h/.cpp` | 收行（緩衝 96 bytes，超過 95 字元整行丟掉）、拆逗號、送 `HELLO`／`ERR`／`SOLVED`／`FAIL`／`DIR`／`POT` |
| `game_state.h/.cpp` | 解析樹莓派送來的每一種指令，存成全域的 `G`（階段、倒數、失誤、序號、各模組的 `CFG`、地圖、平台位置），格式錯就回 `ERR` |
| `input.h/.cpp` | `DebouncedInput`（按鈕、拔線防彈跳）、`Knob`（旋鈕平滑、0–100、分檔＋遲滯） |
| `modules.h/.cpp` | 各模組的 `begin()`／`update(now)` 接在這裡；目前只有心跳燈範例 |

### 加一個模組的方式

1. 新增 `xxx.h`／`xxx.cpp`，提供 `xxxBegin()` 和 `xxxUpdate(uint32_t now)`。
2. `xxxUpdate()` 裡讀 `G` 的欄位、看 `G.events`（這一輪剛收到的訊息，例如 `EV_STAGE`、`EV_STRIKE`、`EV_MAP`）決定要做什麼；要回報就呼叫 `proto::sendSolved(MOD_NAME_BUTTON)` 等函式。**不要改 `G`**，狀態只有樹莓派能改。
3. 在 `modules.cpp` 用 `#if ENABLE_XXX` 把兩個函式接上。
4. 在 `config.h` 打開 `ENABLE_XXX`，腳位寫進 `pins.h`（Mega、Uno 兩組都要寫）。

## 腳位

接線表（含供電）見 [hardware/README.md](../hardware/README.md)。程式裡以 `pins.h` 為準，兩邊要一致。

| 功能 | Mega | Uno（測試用） |
|---|---|---|
| TM1637 CLK／DIO | D2／D3 | D2／D3 |
| 蜂鳴器（無源） | D11 | D4 |
| SG90 訊號 | D5 | D9 |
| RGB 紅／綠／藍 | D6／D7／D8 | D5／D6／D7（和方向鈕共用） |
| 摩斯 LED | D12 | A2 |
| LCD SDA／SCL | D20／D21 | A4／A5 |
| 方向鈕 上／下／左／右 | D22／D23／D24／D25 | D5／D6／D7／D8 |
| 大按鈕 | D26 | D12 |
| 摩斯送出鈕 | D27 | A3 |
| 拔線 1–5（紅黃綠藍白） | D30–D34 | D5–D8、A3（和方向鈕共用） |
| 失誤燈 1／2／3 | D35／D36／D37 | A2／A3／D12（和摩斯、大按鈕共用） |
| 開蓋伺服馬達（結尾） | D4 | 不支援 |
| 拆彈按鈕（結尾） | D28 | 不支援 |
| 點矩陣 DIN／CLK／CS | D51／D52／D53 | D11／D13／D10 |
| 摩斯旋鈕／同步鎖旋鈕 | A0／A1 | A0／A1 |

- 按鈕（含拆彈按鈕）、拔線都用 `INPUT_PULLUP`：按鈕另一腳接 GND，按下＝LOW；拔線一端接腳位、一端接 GND，插著＝LOW、拔掉＝HIGH。
- RGB 只用開／關：紅、藍、黃（紅＋綠）、白（紅＋綠＋藍），不需要 PWM 腳。
- Uno 可以一起開：倒數＋LCD＋失誤燈＋方向鈕＋點矩陣＋同步鎖；按鈕模組、拔線、摩斯要另外測（共用腳位）；結尾（開蓋＋拆彈按鈕）只在 Mega 或 Wokwi 上做。

## 用 Wokwi 模擬（Mega 到手前）

`wokwi/diagram.json` 已經把 Mega 和所有面板元件照 `pins.h` 接好，可以在網頁或 VS Code 上模擬，做法見 [wokwi/README.md](wokwi/README.md)。

## 在電腦上跑測試（選用）

協定解析和防彈跳可以不接板子、在電腦上用 g++ 測（Linux、WSL 或 MSYS2）：

```bash
bash arduino/tests/run.sh      # 在 repo 根目錄執行
```

`tests/mock/Arduino.h` 是假的 Arduino 函式庫，只在測試時用，燒錄不會用到。

## 開發注意

- `loop()` 裡不要用 `delay()`，否則會漏收指令、按鈕判斷會卡住；計時用 `millis()`。
- 不要用 `String`（Uno 只有 2 KB RAM，會碎片化）；固定字串用 `F("...")`、比對用 `PSTR("...")`。
- 兩顆伺服馬達（同步鎖、開蓋）和點矩陣從行動電源的 5V 供電，不要接 Arduino 的 5V；所有 GND 接在一起。
- 換到 Mega 時，LCD 的 I2C 線要從 A4／A5 改接 D20／D21。
