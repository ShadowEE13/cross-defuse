# 通訊協定 PROTOCOL

> **狀態：草稿 v0.2（2026-11-12）**
> 新增或修改任何指令時，請在**同一個 commit** 更新這份文件，並在 PR 勾選「協定有變動」。

## 1. 連線總覽

| 連線 | 介面 | 參數 |
|---|---|---|
| PC（Unity）⇄ 樹莓派 | Wi-Fi UDP | 樹莓派接收 port `5005`；PC 接收 port `5006` |
| 樹莓派 ⇄ Arduino | USB Serial | 115200 baud，8N1 |
| 樹莓派 ⇄ MAX78000（選做） | USB Serial | 115200 baud，8N1 |

**樹莓派是唯一的狀態來源。** 倒數時間、失誤次數、每局隨機屬性、哪些模組已解除，都由樹莓派決定。Unity 和 Arduino 只負責顯示狀態、回報事件，不自己計算。

## 2. 訊息格式

沿用 RPi Lab 3 的做法：ASCII 文字，一行一則訊息，以 `\n` 結尾。

```
指令[,參數1,參數2,...]\n
```

- 指令全大寫，用底線分隔，例如 `GAME_START`
- 參數以逗號分隔，不含空白
- 接收端要忽略 `\r`（Arduino 的 `Serial.println()` 會送出 `\r\n`）
- 收到無法解析的行：回覆 `ERR,<原始內容>`，程式不可以因此當掉
- 樹莓派讀取 MAX78000 時，只處理以 `KW,` 開頭的行，其他行當作除錯訊息忽略（KWS20 範例程式會印出很多 log）

## 3. 模組代號

| 代號 | 模組 | 所在端 | 階段 | 由誰判定解除 |
|---|---|---|---|---|
| `WIRE` | 剪線 | VR | 核心 | Unity |
| `KEYPAD` | 符號鍵盤 | VR | 核心 | Unity |
| `MORSE` | 摩斯閃光 | VR | 選做 | Unity |
| `BUTTON` | 長按按鈕 | 實體 | 核心 | Arduino |
| `DIST` | 距離鎖 | 實體 | 核心 | Arduino |
| `MAZE` | 語音迷宮 | 實體 | 選做 | 樹莓派 |
| `SYNC` | 雙人同步鎖 | 連動 | 核心 | 樹莓派 |

`STATE` 指令中的 `solved_mask`，以及 `MODULES` 指令中的 `enabled_mask`，都依上表順序對應 bit 0～6（`WIRE` = bit 0，`SYNC` = bit 6）。例如 `9` = bit 0 + bit 3 = `WIRE` 和 `BUTTON`。

### 選做模組的開關

選做模組（`MORSE`、`MAZE`）在 `rpi-server/config.yaml` 的 `features` 開關。每局開始前，樹莓派用 `MODULES` 告訴各端這局啟用哪些模組（見 4.2）：

- 沒啟用的模組：樹莓派不送它的 `CFG`；Unity 和 Arduino 收到 `MODULES` 後把它隱藏或關閉。
- 勝利條件：`solved_mask` 包含 `enabled_mask` 的所有 bit。
- 只啟用核心 5 個模組時，`enabled_mask` = 1 + 2 + 8 + 16 + 64 = `91`；全部啟用時是 `127`。

## 4. 指令表

### 4.1 連線握手

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `HELLO` | PC → RPi | — | `HELLO` | Unity 啟動時送出；樹莓派以來源 IP 當作 PC 位址 |
| `HELLO` | RPi → Arduino / MAX78000 | — | `HELLO` | 開啟序列埠後送出 |
| `ACK` | 回覆方 → 發送方 | `HELLO` | `ACK,HELLO` | 握手成功 |

- Arduino Uno / Mega 在序列埠被開啟時會自動重新開機，樹莓派開埠後要等約 2 秒再送 `HELLO`，或持續重送直到收到 `ACK`。
- 樹莓派收到 `HELLO` 時，清除該來源的 `seq` 紀錄（見 4.3），因為對方可能剛重新啟動。

### 4.2 遊戲流程（樹莓派發出）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `MODULES` | RPi → PC / Arduino | `<enabled_mask>` | `MODULES,91` | 每局開始前送出這局啟用的模組（見第 3 節） |
| `CFG` | RPi → PC / Arduino | `<模組>,<參數...>` | `CFG,WIRE,R,B,Y,W` | 每局開始前送出這局的隨機屬性，參數格式依模組定義（TODO）；沒啟用的模組不送 |
| `GAME_START` | RPi → PC / Arduino | `<秒數>` | `GAME_START,300` | 開始倒數 |
| `STATE` | RPi → PC / Arduino | `<剩餘秒數>,<失誤數>,<solved_mask>` | `STATE,287,1,9` | 週期性廣播完整狀態：PC 每 200 ms、Arduino 每 1 s |
| `STRIKE` | RPi → Arduino | `<失誤數>` | `STRIKE,2` | 即時通知失誤，蜂鳴器響 |
| `GAME_OVER` | RPi → PC / Arduino | `WIN` 或 `LOSE` | `GAME_OVER,WIN` | 遊戲結束 |

- PC 端以 `STATE` 中失誤數的增加觸發手把震動。就算 UDP 掉了一個封包，下一個 `STATE` 也會補上。
- UDP 上的 `GAME_OVER` 連送 3 次，接收端重複收到要忽略。

### 4.3 模組事件（回報給樹莓派）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `SOLVED` | PC / Arduino → RPi | `<seq>,<模組>` | `SOLVED,12,WIRE` | 模組解除 |
| `FAIL` | PC / Arduino → RPi | `<seq>,<模組>` | `FAIL,13,KEYPAD` | 操作錯誤，樹莓派失誤數 +1 |
| `ACK` | RPi → 發送方 | `<seq>` | `ACK,12` | 已收到事件 |

`seq` 是發送端自己遞增的編號。UDP 可能掉包，也可能重複送達：

- 發送端 200 ms 內沒收到對應的 `ACK` 就重送，最多 3 次。
- 樹莓派**依來源分開**記錄已處理過的 `seq`；重複收到時只回 `ACK`，不重複計算（否則一次失誤可能被算成兩次）。
- Arduino 走 USB Serial 不會掉包，但為了格式一致，一樣帶 `seq`。

### 4.4 語音迷宮（選做）

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `DIR` | Arduino → RPi | `<方向>` | `DIR,UP` | 按鈕版的方向輸入：Arduino 上 4 顆方向按鈕被按下時送出 |
| `KW` | MAX78000 → RPi | `<方向>,<信心值>` | `KW,UP,92` | 語音版的方向輸入：辨識結果，信心值 0–100 |
| `MAZE_DOT` | RPi → Arduino | `<x>,<y>` | `MAZE_DOT,3,5` | 更新 8×8 矩陣上的光點位置（座標 0–7） |

方向一律是 `UP` / `DOWN` / `LEFT` / `RIGHT`。樹莓派把 `DIR` 和信心值達門檻（TODO）的 `KW` 當成同一種「方向輸入」，迷宮地圖和移動判斷只看方向、不管來源。要用哪一種輸入由 `config.yaml` 的 `features.maze_input` 決定（`buttons` 或 `voice`），另一種來源的訊息直接忽略。這樣先做好按鈕版，之後接上 MAX78000 時，迷宮邏輯不用改。

### 4.5 雙人同步鎖

| 指令 | 方向 | 參數 | 範例 | 說明 |
|---|---|---|---|---|
| `POT` | Arduino → RPi → PC | `<0–100>` | `POT,64` | 實體可變電阻位置；數值變化超過 2 才送，避免塞滿頻寬 |
| `LEVER` | PC → RPi → Arduino | `<0–100>` | `LEVER,30` | VR 拉桿位置，Arduino 換算成 SG90 角度 |

連續數值不需要 `seq` 和 `ACK`：掉了一個封包，下一個數值就會補上。樹莓派同時收到兩邊的數值，由它判定 `SYNC` 是否解除。

## 5. 時序範例

```mermaid
sequenceDiagram
    participant PC as PC (Unity)
    participant RPi as 樹莓派
    participant ARD as Arduino
    participant MAX as MAX78000
    PC->>RPi: HELLO
    RPi->>PC: ACK,HELLO
    RPi->>ARD: HELLO
    ARD->>RPi: ACK,HELLO
    RPi->>PC: MODULES,127
    RPi->>ARD: MODULES,127
    RPi->>PC: CFG,WIRE,R,B,Y,W
    RPi->>ARD: CFG,BUTTON,...
    RPi->>PC: GAME_START,300
    RPi->>ARD: GAME_START,300
    loop 每 200 ms（PC）／ 1 s（Arduino）
        RPi->>PC: STATE,287,0,0
        RPi->>ARD: STATE,287,0,0
    end
    PC->>RPi: FAIL,1,KEYPAD
    RPi->>PC: ACK,1
    RPi->>ARD: STRIKE,1
    MAX->>RPi: KW,UP,92
    RPi->>ARD: MAZE_DOT,3,4
```

## 6. 待決定

- [ ] 各模組 `CFG` 的參數格式
- [ ] MAX78000 是否實作 `HELLO` 握手
- [ ] 語音辨識信心值門檻
- [ ] 8×8 矩陣上終點、標記的顯示方式
- [ ] Unity 端如何設定樹莓派 IP（Inspector 欄位或設定檔）
- [ ] 按鈕版迷宮 4 顆方向按鈕的 Arduino 接腳

## 變更紀錄

| 版本 | 日期 | 內容 |
|---|---|---|
| v0.2 | 2026-11-12 | 標出核心／選做模組；新增 `MODULES`（選做模組開關）與 `DIR`（按鈕版迷宮方向輸入） |
| v0.1 | 2026-11-11 | 初稿 |
