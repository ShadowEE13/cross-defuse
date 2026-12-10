# 繳交前檢查清單

截止時間：**2026-12-14（一）18:00**，之後原則上不能再修改任何檔案。

## README.md（規定必要）

- [ ] 助教照著 README 能把整套系統跑起來
- [ ] 說明各分支
- [ ] 說明每位成員的任務與分工

## 必要檔案

- [ ] 簡報（`docs/slides.pdf`）
- [ ] Demo 影片（`docs/demo.mp4`，或 Release 附件加 YouTube 連結）
- [ ] 原始碼：`unity/`、`rpi-server/`、`arduino/`、`hardware/enclosure/`（`max78000/` 未實作，只有說明）

## 選配（可以寫在 README 裡）

- [ ] 接線圖（`hardware/`）
- [ ] 零件表（`hardware/README.md`）
- [ ] 實驗數據或測試紀錄（`docs/test-log.md`）

## 可重現性

- [ ] 在一台沒裝過專案的電腦上，從 `git clone` 開始照 README 完整跑一次
- [ ] 所有文件中的待填項目都已填完（可用 `git grep -n TODO -- ':!docs/dev-log'` 搜尋；開發日誌裡的舊待辦不用改）
- [ ] Unity、VR SDK、Arduino board package 與 library、Python 的版本都有寫
- [ ] `config.example.yaml` 和實際使用的設定項目一致（demo：`features.morse: false`、`features.finale: true`）
- [ ] Unity 第一次打開專案不會停在範本場景；照 README 開 `Main.unity` 按 Play 能跑

## Git

- [ ] `dev` 已合併進 `main`
- [ ] repo 的預設分支已改回 `main`（Settings → General → Default branch）
- [ ] `main` 已打上 `v1.0-submission` 標籤並推上 GitHub（`git push origin v1.0-submission`）
- [ ] 助教有權限看到 repo（設為 public，或已把助教加為 collaborator）
- [ ] 繳交的 repo 連結正確
- [ ] 兩位成員都有 commit 紀錄
