# arduino/：實體炸彈韌體

Arduino IDE 規定草稿碼的資料夾名稱必須和 `.ino` 檔名相同，所以主程式是 `bomb_firmware/bomb_firmware.ino`，請不要改名。

## 環境

| 項目 | 版本 |
|---|---|
| 開發板 | TODO（例如 Arduino Uno R3 / Mega 2560） |
| Arduino IDE | TODO |

## 需要的 Library

同名的 library 常常有好幾個，請寫清楚作者和版本。以下為範例，依實際使用修改：

| Library | 作者 | 版本 | 用途 |
|---|---|---|---|
| TM1637 | Avishay Orpaz | TODO | 七段顯示器倒數 |
| LedControl | Eberhard Fahle | TODO | 8×8 LED 矩陣（MAX7219 模組） |
| Servo | Arduino（內建） | — | SG90 同步鎖指針 |

## 燒錄

1. 用 USB 把 Arduino 接到電腦
2. Arduino IDE 開啟 `bomb_firmware/bomb_firmware.ino`
3. Tools → Board 選 TODO，Port 選對應的序列埠
4. Upload
5. 燒錄完成後，把 USB 線改接到樹莓派

## 程式結構

| 檔案 | 說明 |
|---|---|
| `bomb_firmware.ino` | `setup()` / `loop()`、序列埠指令解析 |
| `pins.h` | 所有腳位定義（對照 [hardware/README.md](../hardware/README.md) 的接線表） |

## 開發注意

- 序列埠指令以 `\n` 結尾，格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md)。
- `loop()` 裡不要用長時間的 `delay()`，否則會漏收指令。需要計時請用 `millis()`。
