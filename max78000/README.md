# max78000/：語音迷宮（關鍵字辨識）

MAX78000 執行 KWS20 關鍵字辨識。辨識到 up / down / left / right 時，透過 USB Serial 傳給樹莓派（格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 的 `KW` 指令）。

## 環境

| 項目 | 版本 |
|---|---|
| 開發板 | TODO（例如 MAX78000FTHR） |
| MSDK | TODO（版本或安裝日期） |
| IDE | Eclipse（依課程「MAXIM SDK ECLIPSE 教學」設定） |
| 基礎範例 | MSDK `Examples/MAX78000/CNN/kws20_demo` |
| 模型 | TODO：使用 SDK 內建的 KWS20 模型，或自行重新訓練 |

## 專案放置方式

把 `kws20_demo` 複製一份到 `max78000/kws_maze/`，在 Eclipse 匯入這個資料夾再修改。

- 只 commit 這個專案資料夾，**不要**把整個 MSDK 放進 repo。
- `build/` 已列在 `.gitignore`。

## 建置與燒錄

TODO：依實際流程填寫（Eclipse 的建置與燒錄步驟，或 `make` + OpenOCD 的指令）。

## 對範例做了哪些修改

| 檔案 | 修改內容 |
|---|---|
| `main.c` | TODO：只輸出 up / down / left / right，格式改成 `KW,<方向>,<信心值>` |

## 若有重新訓練模型

需要附上：

- 訓練與 synthesis 使用的指令（ai8x-training / ai8x-synthesis）
- 產生的 `cnn.c`、`cnn.h`、`weights.h`
- 資料集來源
