# unity/：VR 端

## 開啟專案

1. 使用 Unity `6000.6.0f1`。在 Unity Hub 選 **Add project from disk**，加入 `unity/CrossDefuseVR/`。
2. 等 Unity 匯入 VR 範本和套件。專案使用 XR Interaction Toolkit `3.6.0` 與 OpenXR `1.18.0`，版本記錄在 `Packages/manifest.json`。
3. 在 Project 視窗開啟 `Assets/_Project/Scenes/Main.unity`。

## 本機測試倒數

1. 依照[伺服器的 Windows 測試流程](../rpi-server/README.md)啟動假 Arduino 和 `server.py --debug`。
2. 在 `Main` 的 `CountdownText` 確認 **Server Countdown → Server Address** 是 `127.0.0.1`，再按 **Play**。等待 `STATE` 時顯示 `--:--`，收到待機狀態後顯示預設局長 `05:00`。
3. 在另一個終端機進入 `rpi-server/`，用同一個 Python 虛擬環境執行 `python tools/fake_unity.py --remote`，輸入 `start`。Unity 的 Game 分頁會開始跟著伺服器倒數。

## 協作規則

- 主場景 `Assets/_Project/Scenes/Main.unity` 由 VR 端負責人修改，避免同時編輯同一份場景造成衝突。
- 每個模組做成獨立的 prefab，放在 `Assets/_Project/Prefabs/Modules/`，再由場景負責人放進主場景。
- 測試自己的模組時，另開測試場景 `Assets/_Project/Scenes/Test_<名字>.unity`。
- 自己做的檔案都放在 `Assets/_Project/` 底下，和 SDK、第三方素材分開。
- `.meta` 檔一定要和對應的檔案一起 commit，漏掉會讓場景出現 Missing Script / Missing Prefab。
- 提交 Unity 專案時包含 `Assets/`、`Packages/`、`ProjectSettings/`。

## 資料夾慣例

```
Assets/_Project/
├── Scenes/            Main.unity、Test_<名字>.unity
├── Prefabs/Modules/   密室、陷阱、同步鎖的 prefab
├── Scripts/
│   ├── Network/       UDP 通訊（依 protocol/PROTOCOL.md）
│   ├── Game/          倒數、失誤、狀態顯示
│   └── Modules/       各模組邏輯
├── Materials/
└── Audio/
```
