# max78000/：語音控制平台（未實作）

> **狀態：沒有實作。** 12/8 決定砍掉這個選做項目，把剩下的時間留給結尾（鑰匙盒）、提示音、模組化炸彈盒和整合測試。這個資料夾只留原本的規劃，給之後想接著做的人參考。

## 原本的規劃

用 MAX78000 做關鍵字辨識（KWS），讓實體玩家用聲音移動平台，效果和方向鈕一樣：

1. MAX78000 跑 MSDK 的 `Examples/MAX78000/CNN/kws20_demo`，只保留 up / down / left / right 四個字。
2. 辨識到時透過 USB Serial 傳給樹莓派：`KW,<方向>,<信心值>`，例如 `KW,UP,92`（格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 的 `KW`）。
3. 樹莓派把信心值超過門檻的 `KW` 當成和 `DIR` 一樣的方向輸入，用 `config.yaml` 的 `features.platform_input`（`buttons`／`voice`）切換來源；平台移動的邏輯不用改。

## 目前 repo 裡有的

| 位置 | 內容 |
|---|---|
| `protocol/PROTOCOL.md` | `KW` 訊息格式、樹莓派只讀 `KW,` 開頭的行 |
| `rpi-server/config.example.yaml` | `serial.max78000`（`enabled: false`）、`features.platform_input: buttons` |
| `rpi-server/crossdefuse/game.py` | `platform_input` 設定會檢查值，但**沒有處理 `KW` 的程式**；維持 `buttons` |

## 之後要做的話

1. 向實驗室借 MAX78000FTHR，照課程「MAXIM SDK ECLIPSE 教學」裝好 MSDK。
2. 把 `kws20_demo` 複製到 `max78000/kws_platform/`，改成只輸出 `KW,<方向>,<信心值>`；只 commit 這個專案資料夾，不要把整個 MSDK 放進 repo（`build/` 已在 `.gitignore`）。
3. 樹莓派加一條 Serial 連線讀 `KW`，`platform_input: voice` 時轉成平台移動；決定信心值門檻和握手方式（PROTOCOL 第 6 節）。
4. 在這份 README 寫上開發板、MSDK 版本、建置與燒錄步驟、對範例改了哪些檔案；有重新訓練模型的話附上 ai8x-training／ai8x-synthesis 的指令和資料集來源。
