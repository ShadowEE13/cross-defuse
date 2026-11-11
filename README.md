# Cross Defuse：虛實交叉拆彈

> 國立陽明交通大學 電機工程學系｜機電整合與延展實境實驗（Mechatronics and XR Lab）2026 期末專題

一位玩家戴上 VR 頭盔拆虛擬炸彈，另一位玩家在現實中拆 Arduino 實體炸彈，但兩人手上的手冊都是**對方**那顆炸彈的。兩人必須互相念手冊、交換線索，在共用的倒數計時內拆完兩顆炸彈。改編自《Keep Talking and Nobody Explodes》。

| | |
|---|---|
| Demo 影片 | TODO：YouTube 連結 ／ [docs/demo.mp4](docs/demo.mp4) |
| 期末簡報 | TODO：[docs/slides.pdf](docs/slides.pdf) |
| 提案報告 | TODO：[docs/proposal.pdf](docs/proposal.pdf) |

---

## 目錄

- [系統架構](#系統架構)
- [模組一覽](#模組一覽)
- [硬體需求](#硬體需求)
- [軟體環境](#軟體環境)
- [安裝與執行](#安裝與執行)
- [遊戲玩法](#遊戲玩法)
- [分支說明](#分支說明)
- [成員分工](#成員分工)
- [專案結構](#專案結構)
- [疑難排解](#疑難排解)
- [AI 使用說明](#ai-使用說明)
- [參考資料](#參考資料)

---

## 系統架構

```mermaid
flowchart LR
    Q["Meta Quest 3S<br/>VR 玩家"] <-->|Quest Link| PC["PC<br/>Unity VR 炸彈"]
    PC <-->|Wi-Fi UDP| RPi["Raspberry Pi<br/>遊戲伺服器"]
    RPi <-->|USB Serial| ARD["Arduino<br/>實體炸彈"]
    RPi <-->|USB Serial| MAX["MAX78000<br/>語音辨識 KWS20"]
```

| 元件 | 角色 |
|---|---|
| PC + Unity | 執行 VR 炸彈場景，經 Quest Link 串流到頭盔 |
| Raspberry Pi | 遊戲伺服器：管理倒數計時、失誤次數、每局隨機屬性，並轉發各端訊息 |
| Arduino | 實體炸彈：按鈕、RGB LED、超音波感測器、8×8 LED 矩陣、七段顯示器、蜂鳴器、伺服馬達 |
| MAX78000 | 語音迷宮：辨識 up / down / left / right |

樹莓派讓實體炸彈不需要接在 PC 上，兩位玩家可以在不同地點遊玩。各端之間的所有指令定義在 [protocol/PROTOCOL.md](protocol/PROTOCOL.md)。

## 模組一覽

| 模組 | 所在端 | 主要元件 | 負責人 |
|---|---|---|---|
| 剪線 | VR | — | TODO |
| 符號鍵盤 | VR | — | TODO |
| 摩斯閃光 | VR | — | TODO |
| 長按按鈕 | 實體 | 按鈕、RGB LED | TODO |
| 距離鎖 | 實體 | HC-SR04 | TODO |
| 語音迷宮 | 實體 | MAX78000、8×8 LED 矩陣 | TODO |
| 雙人同步鎖 | 連動 | 可變電阻 → VR 指針；VR 拉桿 → SG90 指針 | TODO |

共用回饋：TM1637 七段顯示器同步倒數；失誤時蜂鳴器響、VR 手把震動。

## 硬體需求

完整零件表與接線表見 [hardware/README.md](hardware/README.md)。

- PC（Windows，可執行 Meta Quest Link）
- Meta Quest 3S + Link 傳輸線（或 Air Link）
- Raspberry Pi（TODO：型號）
- Arduino（TODO：型號）
- MAX78000（TODO：開發板型號）
- 實體炸彈上的感測器與致動器（見零件表）

## 軟體環境

| 項目 | 版本 |
|---|---|
| Unity | TODO（見 `unity/CrossDefuseVR/ProjectSettings/ProjectVersion.txt`） |
| VR SDK | TODO（Meta XR SDK 或 XR Interaction Toolkit，寫明版本） |
| Meta Quest Link（PC 端） | TODO |
| Raspberry Pi OS | TODO |
| Python | TODO |
| Arduino IDE | TODO（library 清單見 [arduino/README.md](arduino/README.md)） |
| MAXIM MSDK | TODO（見 [max78000/README.md](max78000/README.md)） |

## 安裝與執行

### 0. 取得專案

```bash
git clone https://github.com/<GitHub帳號>/cross-defuse.git
cd cross-defuse
git checkout v1.0-submission   # 繳交版本
```

### 1. 接線

依照 [hardware/README.md](hardware/README.md) 的接線表完成實體炸彈接線，再用 USB 線把 Arduino 和 MAX78000 接到樹莓派。

### 2. 燒錄 Arduino

見 [arduino/README.md](arduino/README.md)。

### 3. 燒錄 MAX78000

見 [max78000/README.md](max78000/README.md)。

### 4. 啟動樹莓派伺服器

```bash
cd rpi-server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml   # 依實際序列埠修改
python server.py
```

TODO：寫出連線成功時終端機會顯示什麼。

### 5. 啟動 VR 端

1. Unity Hub → Add → 選擇 `unity/CrossDefuseVR`（Unity 版本 TODO）
2. 開啟 Meta Quest Link，頭盔進入 Link 模式
3. 開啟場景 `Assets/_Project/Scenes/Main.unity`
4. TODO：在哪個物件的 Inspector 填入樹莓派 IP
5. 按 Play

### 6. 開始遊戲

TODO：說明如何開始一局。

## 遊戲玩法

- 兩位玩家共用倒數計時（TODO 分鐘）和 3 次失誤上限。
- VR 玩家手上是**實體炸彈**的虛擬手冊；實體玩家手上是 **VR 炸彈**的紙本手冊（[manuals/](manuals/)）。
- 有些模組的解法取決於對方炸彈上的資訊，必須交換線索。
- 失誤時實體炸彈蜂鳴器響、VR 手把震動。

TODO：各模組規則摘要。

## 分支說明

| 分支 | 用途 | 規則 |
|---|---|---|
| `main` | 穩定、可執行的版本，也是繳交版本 | 只接受從 `dev` 發出的 Pull Request |
| `dev` | 整合測試 | 只接受從 `feature/*` 發出的 Pull Request |
| `feature/<端>-<模組>` | 單一模組或功能的開發 | 一個模組一條分支，完成後發 PR 合回 `dev` |

開發流程：`feature/*` →（PR）→ `dev` →（整合測試後 PR）→ `main`

### Feature 分支

| 分支 | 內容 | 負責人 |
|---|---|---|
| `feature/unity-setup` | Unity 專案建立、VR SDK 設定 | TODO |
| `feature/unity-network` | Unity 端 UDP 通訊 | TODO |
| `feature/vr-wire-cut` | 剪線模組 | TODO |
| `feature/vr-keypad` | 符號鍵盤模組 | TODO |
| `feature/vr-morse` | 摩斯閃光模組 | TODO |
| `feature/rpi-server` | 樹莓派遊戲伺服器 | TODO |
| `feature/hw-button` | 長按按鈕模組 | TODO |
| `feature/hw-distance-lock` | 距離鎖模組 | TODO |
| `feature/max-voice-maze` | 語音迷宮（MAX78000 + LED 矩陣） | TODO |
| `feature/sync-lock` | 雙人同步鎖 | TODO |

### 版本標籤

| 標籤 | 預計日期 | 里程碑 |
|---|---|---|
| `v0.1` | 11/26 | Repo 結構、通訊協定草稿、定稿報告 |
| `v0.5` | 12/6 | 兩端各 3 個模組完成 |
| `v0.9` | 12/13 | 整合測試完成、demo 影片 |
| `v1.0-submission` | 12/14 | 繳交版本 |

### Commit 訊息格式

```
<類型>(<範圍>): <說明>
```

- 類型：`feat` 新功能、`fix` 修正、`docs` 文件、`refactor` 重構、`chore` 雜項
- 範圍：`vr`、`rpi`、`arduino`、`max`、`protocol`、`docs`
- 範例：`feat(arduino): 長按按鈕依 RGB 顏色判斷放開時機`

## 成員分工

| 成員 | 學號 | 負責項目 |
|---|---|---|
| TODO（A） | TODO | VR 端：Unity 場景、剪線／符號鍵盤／摩斯閃光、Unity UDP 通訊、手把震動 |
| TODO（B） | TODO | 實體端與韌體：Arduino 實體炸彈、MAX78000 語音迷宮、樹莓派伺服器 |
| 共同 | — | 雙人同步鎖、通訊協定、整合測試、炸彈手冊、簡報、demo 影片 |

## 專案結構

```
cross-defuse/
├── README.md
├── protocol/PROTOCOL.md      通訊協定（所有指令）
├── unity/CrossDefuseVR/      Unity VR 專案
├── rpi-server/               樹莓派遊戲伺服器（Python）
├── arduino/bomb_firmware/    實體炸彈韌體
├── max78000/kws_maze/        語音迷宮（MSDK 專案）
├── hardware/                 零件表、接線表、接線圖
├── manuals/                  炸彈手冊
├── docs/                     報告、簡報、demo 影片、繳交檢查清單
└── .github/                  Pull Request 模板
```

## 疑難排解

| 症狀 | 可能原因 | 解法 |
|---|---|---|
| 樹莓派找不到 Arduino 或 MAX78000 | 序列埠路徑不對 | `ls /dev/serial/by-id/` 查詢後更新 `config.yaml` |
| Unity 收不到樹莓派的訊息 | Windows 防火牆擋掉 Unity Editor 的 UDP | 允許 Unity Editor 通過防火牆（私人網路） |
| PC 和樹莓派互相 ping 不到 | 不在同一網段，或校園 Wi-Fi 隔離裝置 | 兩邊連同一個手機熱點或自備路由器 |
| 開啟 Unity 專案時跳出升級提示 | Unity 版本不同 | 安裝「軟體環境」指定的版本 |
| 場景出現 Missing Script / Missing Prefab | `.meta` 檔缺失 | 用 `git clone` 取得完整專案，不要只下載部分檔案 |
| TODO | | |

## AI 使用說明

TODO：說明哪些部分使用了哪些 AI 工具，例如提案示意圖的生成工具、協助規劃 repo 結構與文件模板的工具。

## 參考資料

- Steel Crate Games, *Keep Talking and Nobody Explodes*
- Analog Devices, MSDK：MAX78000 `kws20_demo` 範例
- 課程講義：MechaXRLab2026 Lecture 1–6、Raspberry Pi Lab 1–3、MAX78000 教材
