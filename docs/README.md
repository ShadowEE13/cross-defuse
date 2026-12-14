# docs/：報告、簡報、影片

| 檔案 | 說明 | 期限 |
|---|---|---|
| `proposal.pdf` | 提案報告 | 11/12 |
| `final-report.pdf` | 定稿報告（原始稿 `final-report.md`） | 11/26 |
| `slides.pdf` | 期末簡報（可另附 `slides.pptx` 原始檔） | 12/14 18:00 |
| `demo.mp4` | Demo 影片（建議 50 MB 以下） | 12/14 18:00 |
| `demo-escape-room.mp4` | 密室版 demo（12/14 繳交後補上，頭盔畫面） | — |
| `pi-boot.mp4` | 炸彈盒插電開機到可以開局（12/14 繳交後補上） | — |
| `test-log.md` | 整合測試紀錄（選用） | — |
| `images/` | 報告與 README 用的圖片 | — |
| `dev-log/` | 開發日誌，一天一份 `YYYY-MM-DD.md`；平常寫在 `docs/dev-log` 分支，每週日開一次 PR 合併 | 每週日 |

`docs/` 底下除了 `dev-log/` 以外都是共用檔案，PR 要對方 Approve 才能合併；`dev-log/` 由寫的人自己合併（見 [CONTRIBUTING.md](../CONTRIBUTING.md) 3.6、第 8 節）。

繳交前請逐項確認 [SUBMISSION_CHECKLIST.md](SUBMISSION_CHECKLIST.md)。

## 影片大小

GitHub 超過 50 MiB 的檔案會跳警告，超過 100 MiB 會直接擋下。影片請先壓縮再 commit；壓不下來就放到 GitHub Release 的附件，並在根目錄 README 附上 YouTube 連結。

用 ffmpeg 壓縮的範例：

```bash
ffmpeg -i demo_raw.mp4 -c:v libx264 -preset veryfast -crf 26 -vf scale=-2:1080 -c:a aac -b:a 128k demo.mp4
```

檔案還是太大的話，把 `-crf` 調高（例如 28），或把 `1080` 改成 `720`。
