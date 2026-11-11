# unity/：VR 端

Unity 專案放在 `unity/CrossDefuseVR/`（尚未建立，依下面步驟建立）。

## 第一次建立專案（只需一個人做一次）

1. 先開新分支：
   ```bash
   git switch dev
   git switch -c feature/unity-setup
   ```
2. Unity Hub → New project
   - Editor 版本：TODO（**兩人必須安裝同一個版本**）
   - Template：TODO（依課堂使用的 VR 範本）
   - Project name：`CrossDefuseVR`
   - Location：選這個 `unity/` 資料夾
3. 確認專案設定：
   - Edit → Project Settings → Editor → Asset Serialization → Mode：**Force Text**
   - Edit → Project Settings → Version Control → Mode：**Visible Meta Files**
4. 安裝 VR SDK（Meta XR SDK 或 XR Interaction Toolkit）：用 Package Manager 安裝，套件會記錄在 `Packages/manifest.json`。**不要**把 SDK 檔案直接複製進 `Assets/`。
5. Commit 之前先執行 `git status`，確認清單裡**沒有** `Library/`、`Temp/`、`Logs/`、`UserSettings/`。
6. Commit、push，發 PR 合併到 `dev`。
7. 把 Unity 版本和 SDK 版本填進根目錄 README 的「軟體環境」。

## 協作規則

- 主場景 `Assets/_Project/Scenes/Main.unity` 只由 TODO（VR 端負責人）修改。兩人同時改同一個場景檔，衝突幾乎無法手動合併。
- 每個模組做成獨立的 prefab，放在 `Assets/_Project/Prefabs/Modules/`，再由場景負責人放進主場景。
- 測試自己的模組時，另開測試場景 `Assets/_Project/Scenes/Test_<名字>.unity`。
- 自己做的檔案都放在 `Assets/_Project/` 底下，和 SDK、第三方素材分開。
- `.meta` 檔一定要和對應的檔案一起 commit，漏掉會讓場景出現 Missing Script / Missing Prefab。

## 資料夾慣例

```
Assets/_Project/
├── Scenes/            Main.unity、Test_<名字>.unity
├── Prefabs/Modules/   WireCut、Keypad、Morse、SyncLever …
├── Scripts/
│   ├── Network/       UDP 通訊（依 protocol/PROTOCOL.md）
│   ├── Game/          倒數、失誤、狀態顯示
│   └── Modules/       各模組邏輯
├── Materials/
└── Audio/
```
