# arduino/wokwi/：用 Wokwi 模擬整個炸彈盒

不用實體零件，也可以在 [Wokwi](https://wokwi.com) 模擬器上用 Mega 2560 跑韌體：所有面板元件都接好了，腳位和 `bomb_firmware/pins.h` 的 Mega 那組一樣。

| 檔案 | 用途 |
|---|---|
| `diagram.json` | 接線圖：Mega＋點矩陣、TM1637、LCD、失誤燈×3、方向鈕×4、大按鈕＋RGB、摩斯 LED／旋鈕／送出鈕（摩斯碼未實作，這三個只是保留接線、沒有程式控制）、同步鎖旋鈕＋SG90、蜂鳴器、拔線×5、結尾的鑰匙盒門鎖伺服馬達（`servo_keybox`）＋拆彈鑰匙開關（滑動開關 `key_final`） |
| `libraries.txt` | 網頁版要裝的 library |
| `wokwi.toml` | VS Code 的 Wokwi 擴充功能用，指向 Arduino IDE 匯出的 .hex／.elf |

## 方法一：網頁版（最快）

1. 到 wokwi.com → New Project → **Arduino Mega**。
2. 把 `diagram.json` 的內容貼進網頁上的 `diagram.json` 分頁（整份取代）。
3. 新增 `libraries.txt` 分頁（Library Manager 分頁 → 也可以直接按 + 加入），貼上 `libraries.txt` 的內容。
4. 把 `bomb_firmware/` 裡的檔案一個一個加進去（`sketch.ino` 換成 `bomb_firmware.ino` 的內容，其他 `.h`／`.cpp` 用「New file」加同名分頁）。
5. 按綠色的執行鍵。下方 Serial Monitor 可以直接打指令（例如 `HELLO`、`DUMP`）。

## 方法二：VS Code（改程式比較方便）

1. VS Code 安裝 **Wokwi Simulator** 擴充功能（第一次啟動會要你到 Wokwi 網站拿授權，有免費方案）。
2. Arduino IDE 開 `bomb_firmware.ino`，板子選 Mega，按 **Sketch → Export Compiled Binary**。
3. VS Code 開啟 `arduino/wokwi/diagram.json`，按 F1 → `Wokwi: Start Simulator`。
4. 改了程式要重新 Export 一次，模擬器會自動重新載入。

## 操作方式

| 元件 | 怎麼操作 |
|---|---|
| 方向鈕 | 點按鈕，或鍵盤方向鍵 |
| 大按鈕 | 點按鈕，或空白鍵（按住不放＝長按） |
| 摩斯送出鈕 | 未實作，按了沒反應 |
| 拆彈鑰匙開關（結尾） | 滑動開關 `key_final`：撥到 1 號腳那一邊＝ON（接 GND）、另一邊＝OFF。方向相反就把 diagram.json 的 `key_final:1` 改成 `key_final:3` |
| 同步鎖旋鈕（`pot_sync`） | 點旋鈕後拖曳（`pot_morse` 未實作，轉了沒反應） |
| 拔線 | 5 個滑動開關由左到右是紅、黃、綠、藍、白。中間腳接 Arduino、1 號腳接 GND：撥到 1 號腳那一邊＝線插著，撥到另一邊＝拔掉。如果方向剛好相反，把 diagram.json 裡 `wireN:1` 改成 `wireN:3` |

## 同步鎖（④）在 Wokwi 上試

Serial Monitor 依序打 `MODULES,13`、`CFG,SYNC,3,6`、`GAME_START,300`、`STAGE,SYNC`：馬上印出一行 `POT,<值>`，之後拖曳同步鎖旋鈕（`pot_sync`）會一直印新的 `POT`；打 `LEVER,0`、`LEVER,100`、`LEVER,67`，SG90（`servo1`）的舵臂跟著轉。模擬器的舵臂角度只是參考，實體要照 arduino/README「SG90 校正」對刻度貼紙。

## 拔線（⑥）在 Wokwi 上試

開機後 `DUMP` 看 `wires=`：5 個滑動開關都撥到「插著」那邊要是 `wires=11111`，不對就照上表把 `wireN:1` 改成 `wireN:3`。接著打 `MODULES,13`、`CFG,WIRES,2`、`GAME_START,300`、`STAGE,DEFUSE`，撥第 2 個開關（黃）印出 `SOLVED,…,WIRES`；再開一局撥別的開關印出 `FAIL,…,WIRES`。

## 和實體接線不同的地方

- 模擬器裡所有元件都從 Mega 的 5V 供電；**實體接線時兩顆伺服馬達和點矩陣要接行動電源的 5V**（見 `hardware/README.md`）。
- RGB LED、摩斯 LED、失誤燈在模擬器裡沒有串電阻，實體接線每顆 LED（RGB 每個顏色）要串 220 Ω。
- 蜂鳴器在模擬器裡用 `tone()` 會有聲音，記得把電腦音量調小。
- 模擬器的大按鈕是常開按鈕，實體是常閉：在 Wokwi 上模擬時把 `config.h` 的 `BIG_BUTTON_NC` 改成 0（實體燒錄前改回 1）。
