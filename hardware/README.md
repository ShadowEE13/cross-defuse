# hardware/：硬體

實體炸彈盒裡有：樹莓派 4（遊戲伺服器）、Arduino Mega 2560（所有面板元件）、行動電源、麵包板（5V／GND 分配）。炸彈盒的面板與盒內配置見 [enclosure/README.md](enclosure/README.md)，腳位在程式裡的定義見 [arduino/bomb_firmware/pins.h](../arduino/bomb_firmware/pins.h)。

## 零件表（BOM）

「來源」：課程套件、借用（實驗室，可以用到學期結束）、自購（先自己買再報銷，要統一發票並打學校統編；總額超過 1000 元才要先跟助教報備，目前預估約 NT$900）、自備。單價、購買批次和狀態在零件清單（Sheet）追蹤：第一批先買倒數、點矩陣、方向鈕、同步鎖、按鈕模組、拔線要用的，摩斯碼和結尾的零件放第二批（助教 11/19 建議先讓整局能玩完）。

| 元件 | 型號／規格 | 數量 | 用途 | 來源 |
|---|---|---|---|---|
| Arduino | Mega 2560 | 1 | 實體炸彈主控（向實驗室借） | 借用（實驗室） |
| Raspberry Pi | Pi 4 Model B | 1 | 遊戲伺服器 | 借用（實驗室） |
| microSD 卡 | 32 GB（16 GB 以上即可） | 1 | Raspberry Pi OS | 隨 Pi 借用 |
| 行動電源 | 5V、雙 USB 輸出、單口 3 A（規格見下方「供電」） | 1 | 炸彈盒供電 | 自備 |
| USB 線 | USB-A ↔ USB-B | 1 | Pi ↔ Mega（通訊＋Mega 供電） | 自備 |
| USB 線 | USB-A／C ↔ USB-C，能過 3 A | 1 | 行動電源 → Pi | 自備 |
| USB 轉接板 | USB-A 公頭轉 2.54 mm 排針（或剪開的 USB 線） | 1 | 行動電源 → 麵包板 5V 電源軌 | 自備 |
| 8×8 點矩陣 | MAX7219 模組（晶片已焊好的成品） | 1（另買 1 片備品） | 密室地圖 | 自購 |
| 七段顯示器 | TM1637 4 位數 | 1 | 倒數 | 自購 |
| LCD | 16×2，I2C 轉接板（PCF8574） | 1 | 第 1 行階段提示（摩斯頻率、拉桿目標等）、第 2 行炸彈序號 | 借用（實驗室） |
| 方向鈕 | 24 mm 街機按鈕（含微動開關） | 4 | 移動平台 | 自購 |
| 大按鈕 | 60 mm 圓頂按鈕 | 1 | 按鈕模組 | 自購 |
| RGB LED | 共陰（共陽也可，改 `config.h`） | 1 | 按鈕模組燈條 | 課程套件 |
| 摩斯 LED | 5 mm | 1 | 摩斯碼 | 課程套件 |
| 摩斯送出鈕 | 24 mm 街機按鈕（同方向鈕） | 1 | 摩斯碼 | 自購 |
| 可變電阻 | 10 kΩ 線性（B10K） | 2 | 摩斯旋鈕、同步鎖旋鈕 | 課程套件 |
| 伺服馬達 | SG90 | 1 | 同步鎖指針 | 課程套件 |
| 伺服馬達 | MG90S（金屬齒輪，力氣較大；尺寸同 SG90） | 1 | 結尾開蓋 | 自購 |
| 拆彈按鈕 | 紅色 24 mm 街機按鈕（同方向鈕），或約 30 mm 紅色按鈕 | 1 | 結尾：蓋子打開後按下通關 | 自購 |
| 失誤燈 | 紅色 LED 5 mm | 3 | 失誤次數 | 課程套件 |
| 小門材料 | 鉸鏈 ×2（或膠帶鉸鏈）、小彈簧或橡皮筋 | — | 結尾的蓋子（見 enclosure/README） | 自備 |
| 蜂鳴器 | 無源（用 `tone()`） | 1 | 失誤、爆炸音效 | 課程套件 |
| 杜邦線 | 紅、黃、綠、藍、白 各 1 | 5 | 拔線 | 課程套件 |
| 電阻 | 220 Ω | 7 | RGB 三色、摩斯 LED、失誤燈 ×3 | 課程套件 |
| 電解電容 | 470 µF／10 V 以上 | 2 | 兩顆伺服馬達的電源 | 課程套件 |
| 麵包板 | 半尺寸 | 1 | 5V／GND 分配 | 課程套件 |
| MAX78000 | MAX78000FTHR（板上有麥克風） | 1 | 語音控制平台（選做） | 借用（實驗室，要做時再拿） |
| Meta Quest 3S＋Link 線、PC | — | 各 1 | VR 頭盔、執行 Unity | 自備 |

## 供電

```mermaid
flowchart LR
    PB["行動電源"] -- "USB 口 A（5V 3A）" --> PI["Raspberry Pi 4"]
    PI -- "USB（通訊＋供電）" --> MEGA["Arduino Mega 2560"]
    PI -. "USB（選做）" .-> MAX["MAX78000"]
    PB -- "USB 口 B → 轉接板" --> RAIL["麵包板 5V 電源軌"]
    RAIL --> SG["SG90（同步鎖）"]
    RAIL --> LID["開蓋伺服馬達"]
    RAIL --> MAT["MAX7219 點矩陣"]
    MEGA -- "Mega 的 5V 腳" --> LOW["TM1637、LCD、旋鈕×2、LED、失誤燈、蜂鳴器"]
    RAIL -. "只接 GND，5V 不接" .- MEGA
```

規則：

1. **Mega 由樹莓派的 USB 供電**（USB 線同時是 Serial）。Mega 自己的 5V 腳只給小電流的東西：TM1637、LCD、兩顆旋鈕、LED、失誤燈、蜂鳴器。
2. **兩顆伺服馬達和點矩陣接麵包板的電源軌**，由行動電源另一個 USB 口供電。伺服馬達卡住時電流可達數百 mA，接在 Mega 的 5V 會超過 USB 保險絲（500 mA），讓 Mega 重開機。
3. **電源軌的 5V 不要接到 Mega 的 5V 腳**，只把 GND 接在一起。Mega 同時接著 USB 時，外部 5V 灌進 5V 腳會和 USB 的 5V 互相打架，有人因此燒壞過 Mega 的 USB 埠（[Arduino 論壇](https://forum.arduino.cc/t/driving-mega2560-from-external-5v-bricks-usb-port/80894)）。
4. **所有 GND 接在一起**：電源軌 GND ↔ Mega GND（樹莓派和 Mega 已經透過 USB 線共地）。
5. 旋鈕的兩端接 **Mega 的 5V／GND**（不要接電源軌），`analogRead()` 的參考電壓才一致。
6. 兩顆伺服馬達旁邊（電源軌上）各並一顆 470 µF 電容，吸收啟動時的電流突波。

### 電流預算

| 由誰供電 | 元件 | 平常 | 最大 | 依據 |
|---|---|---|---|---|
| Mega 5V（經 Pi 的 USB） | Mega 2560 本身 | 約 50 mA | — | [Arduino 論壇](https://forum.arduino.cc/t/arduino-mega-2560-rev-3-maximum-current-draw-from-the-5v-out/616211) |
| | TM1637 | 約 20 mA | 約 80 mA | 估計，零件到手後量 |
| | LCD 背光 | 約 20 mA | 約 30 mA | 估計，零件到手後量 |
| | RGB LED（220 Ω） | 0（放開時不亮） | 約 32 mA（白＝三色全亮） | 計算：(5 − Vf) ÷ 220 Ω |
| | 摩斯 LED（220 Ω） | 約 7 mA（閃爍平均） | 約 14 mA | 計算 |
| | 失誤燈 ×3（220 Ω） | 0–41 mA | 約 41 mA（3 顆全亮） | 計算 |
| | 無源蜂鳴器 | 0 | 約 30 mA | 估計 |
| | 旋鈕 10 kΩ × 2 | 1 mA | 1 mA | 計算 |
| | **小計** | **約 100 mA** | **約 280 mA** | Mega 的 USB 保險絲 500 mA |
| 電源軌（行動電源口 B） | SG90 | 約 10 mA（不動） | 移動 100–250 mA，卡住 360–650 mA | [protosupplies](https://protosupplies.com/product/servo-motor-micro-sg90/)、[pcboard](https://www.pcboard.ca/sg90-servo) |
| | 開蓋伺服馬達 | 約 10 mA（不動） | 同 SG90；只在 `FINAL` 開蓋時動一次 | 同上 |
| | MAX7219 點矩陣 | 10 mA 以下（亮度 3、只亮十幾顆） | 實測全亮約 67 mA；規格書最壞 330 mA | [Arduino 論壇實測](https://forum.arduino.cc/t/max7219-and-8x8-led-matrix-modules-measured-current-used/291329) |
| | **小計** | **約 30 mA** | **約 0.7–1 A**（兩顆伺服馬達不會同時動：同步鎖只在 `SYNC`、開蓋只在 `FINAL`） | |
| 行動電源口 A | Raspberry Pi 4 本身 | 約 600 mA | 建議電源 3.0 A | [Raspberry Pi 官方文件：電源](https://www.raspberrypi.com/documentation/computers/raspberry-pi.html#power-supply) |
| | Pi 的 USB 輸出（Mega＋選做 MAX78000） | 約 100 mA＋MAX78000 | Pi 4 的 USB 合計上限 1.2 A | 同上 |
| | **小計** | **約 0.8–1 A** | **需要能給到 3 A 的口** | |

結論：平常全部加起來約 1 A（5 W），尖峰約 2.5–3 A。Mega 那一側最多約 280 mA，離 500 mA 保險絲還有不少餘裕。

### 行動電源怎麼選

- **兩個 USB 輸出口**，其中一個能穩定給 **5V 3A**（給 Pi 4）；兩口同時輸出時的總輸出最好 ≥ 4 A（20 W）。很多行動電源標「最大 3 A」是兩口加起來，買之前看規格。
- 容量 10000 mAh（約 37 Wh）：照平常約 5 W、轉換效率八成算，大約可以用 5 小時，demo 和整天測試都夠，但 demo 前還是要充滿。
- **低電流自動斷電**：電源軌平常只有約 30 mA，有些行動電源會以為沒在用而把那個口關掉。到手後先接上兩顆伺服馬達和點矩陣、靜置 2 分鐘，看會不會斷電；會的話換一顆有「小電流模式」的，或在電源軌加一個固定負載（例如 100 Ω／1 W 電阻，約 50 mA）。
- Pi 4 開機後跑 `vcgencmd get_throttled`，結果要是 `0x0`；不是的話代表電壓不夠，換線或換口。
- 為什麼是 Pi 4 不是 Pi 5：Pi 5 接一般 5V 3A 電源時，USB 輸出會被限制在 600 mA（[Raspberry Pi 官方說明，論壇轉述](https://forums.pimoroni.com/t/psus-for-raspberry-pi-5/23351)），而且要 5 A 的電源才能發揮全速，行動電源很難滿足。

## 接線表（Arduino Mega 2560）

和 `pins.h` 的 Mega 那組一致；改腳位時兩邊一起改。按鈕、拔線都用 `INPUT_PULLUP`（內部上拉），不用另外接電阻。

| 元件 | 元件腳位 | 接到 | 備註 |
|---|---|---|---|
| TM1637 | CLK／DIO | D2／D3 | |
| | VCC／GND | Mega 5V／GND | |
| LCD（I2C） | SDA／SCL | D20／D21 | Mega 的 I2C 不在 A4／A5；位址 0x27 或 0x3F（`config.h`） |
| | VCC／GND | Mega 5V／GND | 背光太暗或太亮，轉 I2C 板上的可變電阻 |
| MAX7219 點矩陣 | DIN／CLK／CS | D51／D52／D53 | |
| | VCC／GND | **電源軌 5V**／GND | |
| SG90（同步鎖） | 橘（訊號） | D5 | |
| | 紅／棕 | **電源軌 5V**／GND | 旁邊並 470 µF（長腳接 5V） |
| 開蓋伺服馬達（結尾） | 橘（訊號） | D4 | |
| | 紅／棕 | **電源軌 5V**／GND | 旁邊並 470 µF |
| 方向鈕 上／下／左／右 | 一腳 | D22／D23／D24／D25 | 另一腳接 GND，按下＝LOW |
| 大按鈕 | 一腳 | D26 | 另一腳接 GND。圓頂按鈕自帶的 LED 多半是 12 V，不要接 |
| 摩斯送出鈕 | 一腳 | D27 | 另一腳接 GND |
| 拆彈按鈕（結尾） | 一腳 | D28 | 另一腳接 GND |
| RGB LED（共陰） | R／G／B | 各串 220 Ω 接 D6／D7／D8 | 最長腳（共陰）接 GND；共陽的話長腳接 Mega 5V，`config.h` 設 `RGB_COMMON_ANODE 1` |
| 摩斯 LED | 長腳（+） | 串 220 Ω 接 D12 | 短腳接 GND |
| 失誤燈 1／2／3 | 長腳（+） | 各串 220 Ω 接 D35／D36／D37 | 短腳接 GND |
| 無源蜂鳴器 | + | D11 | − 接 GND |
| 摩斯旋鈕（10 kΩ） | 中間腳 | A0 | 兩端接 Mega 5V／GND（轉的方向相反就把兩端對調） |
| 同步鎖旋鈕（10 kΩ） | 中間腳 | A1 | 同上 |
| 拔線 1–5（紅黃綠藍白） | 線的一端 | D30／D31／D32／D33／D34 | 另一端接 GND。插著＝LOW、拔掉＝HIGH |
| 電源軌 | GND | Mega GND | **只接 GND**，5V 不接 Mega |
| Mega | USB-B | Pi 的 USB-A | Serial＋Mega 供電 |
| MAX78000（選做） | USB | Pi 的 USB-A | |

Mega 到手前，可以用 [arduino/wokwi](../arduino/wokwi/README.md) 在模擬器上把整套接線跑一次；Uno 階段的腳位見 [arduino/README.md](../arduino/README.md)。

## 接線圖

TODO：實際接好後拍照放 `wiring.jpg`，或匯出 Wokwi 的接線截圖。
