# Git 協作流程與規範

Cross Defuse 兩人共用的 Git 規則。不確定怎麼做時先查這份文件；查不到就在群組問，不要硬做。

所有指令都在 **Git Bash** 中、`cross-defuse` 資料夾裡執行。`<尖括號>` 的部分要換成實際名稱。

---

## 0. 五條核心規則

1. **不直接在 `main`、`dev` 上 commit。** 所有修改都在自己的分支做，透過 Pull Request（PR）合併。
2. **開工前先 `pull`，收工前一定 `push`。**
3. **不 force push（`git push -f`）**，不修改已經 push 出去的歷史。
4. **共用檔案修改前先在群組講一聲**（清單見第 8 節），而且一定要對方 Approve 才能合併。
5. **commit 前先看 `git status`**，確認沒有不該進 repo 的檔案。

### 每天的流程（速查）

```bash
git switch dev && git pull                 # 1. 取得最新的 dev
git switch -c feature/<模組>                # 2. 開新分支（已有分支就 git switch feature/<模組>，再 git merge dev --no-edit）
# ……寫程式……
git status                                  # 3. 看改了什麼
git add <檔案>                              # 4. 加入要 commit 的檔案
git commit -m "feat(<範圍>): <說明>"        # 5. commit（重複 3～5）
git push -u origin feature/<模組>          # 6. 推上 GitHub（之後只要 git push）
# 7. GitHub 開 PR：base 選 dev → 照 3.6 判斷要不要等對方 Approve → 合併
```

---

## 1. 一次性設定（每台電腦做一次）

```bash
git config --global user.name "<你的名字>"
git config --global user.email "<GitHub 帳號綁定的 email>"
git config --global pull.rebase false          # git pull 一律用 merge
git config --global core.editor "code --wait"  # 用 VS Code 寫 commit 訊息（沒裝 VS Code 就跳過這行）
```

- email 一定要是 GitHub 帳號綁定的那個，否則 commit 不會算進你的貢獻紀錄。
- 如果 Git 突然跳進一個看不懂的編輯畫面（vim），輸入 `:wq` 再按 Enter 就能存檔離開。

組員第一次取得專案：

```bash
git clone https://github.com/ShadowEE13/cross-defuse.git
cd cross-defuse
git switch dev
```

Windows 上 `git add` 時出現「LF will be replaced by CRLF」是正常的警告，忽略即可。

Discord 的通知設定（詳見第 13 節）：

- `#github-pr`：通知設定改成「**所有訊息**」
- `#github-commits`：通知設定改成「**只有 @提及**」

---

## 2. 分支

```
main          穩定、可執行的版本；只在里程碑時從 dev 合併
 └ dev        整合分支；平常所有 PR 的目標
    ├ feature/…   新模組、新功能
    ├ fix/…       修 bug
    └ docs/…      只改文件
```

| 前綴 | 用途 | 範例 |
|---|---|---|
| `feature/` | 新模組、新功能 | `feature/vr-wire-cut`、`feature/hw-button` |
| `fix/` | 修 bug | `fix/rpi-duplicate-strike` |
| `docs/` | 只改文件 | `docs/git-workflow` |

- 分支名稱全小寫、英文、用 `-` 連接。
- 端的代號：`vr`、`hw`（Arduino 實體端）、`rpi`、`max`、`unity`、`sync`。
- 預計的 feature 分支清單見 [README 的分支說明](README.md#分支說明)。
- **已合併的分支在繳交前不要刪**：README 要說明分支，助教也會看歷史。
- 同一個模組之後還要改，可以繼續用原本的分支，但開工前要先把最新的 `dev` 合進來（見第 4 節）。

### 分支與標籤保護（GitHub Rulesets）

repo 在 Settings → Rules → Rulesets 設了三組規則：

| 規則 | 對象 | 內容 |
|---|---|---|
| `protect-dev` | `dev` | 只能透過 PR 合併（不強制 Approve，要不要等對方照第 3.6 節）、只允許 Merge、禁止 force push 和刪除 |
| `protect-main` | `main` | 只能透過 PR 合併、需要 1 個 Approve、只允許 Merge、禁止 force push 和刪除 |
| `protect-release-tags` | `v*` 標籤 | 推上去之後不能移動、不能刪除；仍然可以建立新標籤 |

- **規則要等 repo 擁有者的 GitHub Pro 生效才會執行**（private repo 的限制；Pro 透過 GitHub Student Developer Pack 申請）。在那之前請自己遵守第 0 節的規則，直接 push 到 `dev`／`main` 時 Discord 也會發警告。
- Bypass list 留空：repo 擁有者也一樣要遵守。
- 不要勾 Require linear history，會擋掉 merge commit。
- push 被拒絕、訊息裡有 `GH013: Repository rule violations`：先看錯誤訊息列出是哪一條規則擋下的。只有**直接 push 到 `dev` 被擋**時，才照第 10 節「不小心直接 commit 在 `dev` 上」把 commit 搬到新分支，再發 PR；其他情況（例如 `main` 或標籤）先停手，在群組問。

---

## 3. 日常流程

### 3.1 開新分支

```bash
git switch dev
git pull
git switch -c feature/vr-wire-cut
```

### 3.2 寫程式、commit（重複進行）

```bash
git status
git add arduino/
git commit -m "feat(arduino): 長按按鈕讀取與防彈跳"
```

- `git add .` 可以用，但前一步一定要看過 `git status`。
- **完成一個能用一句話說明的小步驟，就 commit 一次。** 不要把一整天的修改塞成一個 commit。
- Unity 的修改要先存檔：`Ctrl+S` 存場景，File → Save Project 存 prefab 和設定，不然檔案根本還沒寫進硬碟。

### 3.3 Push

```bash
git push -u origin feature/vr-wire-cut   # 這條分支第一次 push
git push                                 # 之後
```

每天收工前至少 push 一次：等於備份，對方也看得到你的進度。

### 3.4 開 Pull Request

開 PR 之前，先照第 4 節把最新的 `dev` 合進自己的分支。有衝突就在自己電腦上解決，不要留到 GitHub 上。

1. GitHub repo 頁面 → **Pull requests** → **New pull request**
2. **base 選 `dev`**，compare 選你的分支。開發期間 repo 的預設分支是 `dev`，base 通常已經選好，但還是要看一眼。
3. 標題用 commit 格式，例如 `feat(vr): 剪線模組`
4. 填寫自動出現的 PR 模板（做了什麼、怎麼測試、協定有沒有變動）
5. 右側 **Reviewers**：動到共用檔案或對方負責的資料夾時**一定要選對方**；只動自己負責的資料夾可以選也可以不選（選了＝讓對方知道有這件事，不用等他）
6. **Create pull request**。有選 reviewer 時，Discord 的 `#github-pr` 會自動 @ 對方，不用另外通知。

### 3.5 Review（由對方進行）

到 PR 的 **Files changed** 頁面看修改內容，然後送出 review：

| 選項 | 意思 |
|---|---|
| Approve | 沒問題，可以合併 |
| Comment | 有建議，但不擋合併 |
| Request changes | 要改完才能合併 |

- 要等你 Approve 的 PR（動到共用檔案或你負責的資料夾），收到後 **24 小時內回應**。超過 24 小時沒人 review 的 PR，每天 21:00 會在 `#github-pr` 被提醒。
- 對方只動自己資料夾、已經自己合併的 PR，有空再看就好；有問題直接在 PR 留言，要改的部分另開 PR。
- 看不懂就留言問。review 的目的是讓兩個人都知道對方改了什麼，不是挑錯。

### 3.6 合併

先看這個 PR 動到哪些檔案，決定要不要等對方 Approve：

| PR 動到的檔案 | 合併規則 |
|---|---|
| 只有**自己負責的資料夾**（見下表） | **可以自己合併**，不用等 Approve。合併前確認：沒有衝突、沒勾「先不要合併」、PR 模板的「怎麼測試的」有寫實際跑過的結果 |
| 有**共用檔案**（第 8 節），或有**對方負責的資料夾** | **一定要對方 Approve** 才能合併（前提見下方） |
| `dev` → `main` 的里程碑 PR | 照第 11 節：兩人都實際跑過系統，對方 Approve 才合併 |

| 誰負責 | 資料夾 |
|---|---|
| 實體端、韌體、樹莓派（馮奕勛） | `arduino/`、`rpi-server/`、`hardware/`、`max78000/` |
| VR 端（江翰霖） | `unity/` |
| 寫的人自己 | `docs/dev-log/` 裡自己寫的日誌 |

要對方 Approve 的 PR，對方 Approve 後**開 PR 的人或按 Approve 的人都可以按合併**。Approve 的人要合併前，先確認下面 4 點都成立；有任何一點不成立，就留給開 PR 的人合併。

| 前提 | 怎麼確認 |
|---|---|
| 開 PR 的人沒有喊停 | PR 不是 **Draft**，PR 模板也沒有勾「先不要合併」 |
| Approve 的是最新版本 | Approve 之後沒有新的 commit。有新 commit 時，reviewer 要重新檢查最新的差異（Files changed）並**再送出一次 Approve**，才能合併；不能沿用舊版本的 Approve（GitHub 不會自動取消舊的 Approve） |
| 沒有衝突 | PR 頁面顯示 **This branch has no conflicts with the base branch**；有衝突交回開 PR 的人解決 |
| 沒有改到 `protocol/PROTOCOL.md` | 協定一改兩端都要跟著改，合併的時間點由開 PR 的人決定 |

「Approve 的是最新版本」不論誰合併都適用：開 PR 的人在對方 Approve 後又推了新 commit，也要等對方重新 Approve 才能合併。對方按了 **Request changes**，要改完、對方重新 Approve 才能合併；只動自己資料夾的 PR 被 Request changes 時，也要先處理完再合併。

合併步驟（誰按都一樣）：

- **Merge pull request** → 選 **Create a merge commit** → **Confirm merge**。
- 合併後 GitHub 會出現 **Delete branch** 按鈕，**不要按**。
- `#github-pr` 會自動通知合併，不用另外在群組講。

開 PR 的人：

- 還沒寫完、不需要 review：開成 **Draft**（Create pull request 旁的箭頭 → **Create draft pull request**），準備好再按 **Ready for review**。
- 想先讓對方 review，但還不能合併（例如要等另一端一起改）：在 PR 模板勾「先不要合併」並寫原因，可以合併時再取消勾選。
- 只動自己資料夾、可以自己合併的 PR，合併後 `#github-pr` 會自動通知，對方就知道了。

### 3.7 合併後

```bash
git switch dev
git pull
```

---

## 4. 讓自己的分支跟上 dev

對方的 PR 合併進 `dev` 之後，如果你要用到對方的程式、PROTOCOL.md 有變動，或是你準備開 PR，就要先更新自己的分支：

```bash
git switch dev
git pull
git switch feature/vr-wire-cut
git merge dev --no-edit
git push
```

**用 `merge`，不要用 `rebase`。** rebase 會改寫歷史，之後必須 force push。

---

## 5. Commit 訊息規範

```
<類型>(<範圍>): <說明>
```

| 類型 | 用途 |
|---|---|
| `feat` | 新功能 |
| `fix` | 修 bug |
| `docs` | 文件 |
| `refactor` | 重構（功能不變） |
| `test` | 測試程式、測試紀錄 |
| `chore` | 雜項：設定檔、`.gitignore`、套件 |

| 範圍 | 對應資料夾 |
|---|---|
| `vr` | `unity/` |
| `rpi` | `rpi-server/` |
| `arduino` | `arduino/` |
| `max` | `max78000/` |
| `protocol` | `protocol/PROTOCOL.md` |
| `hw` | `hardware/` |
| `docs` | `docs/`、`manuals/`、README |

| ✅ 好的 | ❌ 不好的 |
|---|---|
| `feat(vr): 剪線模組依序號判斷正確的線` | `update` |
| `fix(rpi): 重複收到 FAIL 時不再重複計算失誤` | `修改` |
| `docs(protocol): 新增 MAZE_DOT 指令` | `final2` |

- 說明寫「做了什麼」，中英文都可以，結尾不加句號。
- 一個 commit 只做一件事。同時改了兩件不相關的事，就分兩次 `git add` + `git commit`。

---

## 6. 什麼可以 commit

| ✅ 要 commit | ❌ 不要 commit |
|---|---|
| 原始碼 | `Library/`、`Temp/`、`Logs/`、`UserSettings/`（已被 `.gitignore` 排除） |
| Unity 的 `.meta` 檔（一定要跟對應的檔案一起） | `rpi-server/config.yaml`（含序列埠與網路設定） |
| `Packages/manifest.json`、`ProjectSettings/` | MSDK 本體、Arduino library 本體 |
| `config.example.yaml` | 原始錄影檔、任何超過 50 MB 的檔案 |
| 壓縮過的 demo 影片（< 50 MB）、簡報與手冊 PDF | `~$` 開頭的 Office 暫存檔 |

`git status` 出現意料之外的東西（例如 `Library/`、大量不認識的檔案）時，**先停手，在群組問**。

---

## 7. Unity 協作規則

- **主場景 `Assets/_Project/Scenes/Main.unity` 只由 VR 端負責人修改。** 場景檔衝突幾乎無法手動合併。
- 每個模組做成獨立的 prefab，放在 `Assets/_Project/Prefabs/Modules/`，再交給場景負責人放進主場景。
- 測試自己的東西用個人測試場景：`Assets/_Project/Scenes/Test_<名字>.unity`。
- **搬移、改名檔案要在 Unity 的 Project 視窗裡做**，不要在檔案總管裡做，否則 `.meta` 會對不上，引用會斷掉。
- 安裝套件、改 Project Settings 之前，先在群組說一聲。
- 兩人使用同一個 Unity 版本（見 README「軟體環境」）。

---

## 8. 共用檔案的修改流程

共用檔案（兩端都會用到、或代表整個專案的檔案）：

- `protocol/`（`PROTOCOL.md`）、`manuals/`（謎題規則）
- 根目錄 `README.md`、`CONTRIBUTING.md`
- `.github/`（PR 模板、Discord 通知）、`.gitignore`、`.gitattributes`
- `docs/` 裡除了 `docs/dev-log/` 以外的所有檔案：報告與簡報（`final-report*`、`proposal.pdf`、`slides*`）、demo 影片、`SUBMISSION_CHECKLIST.md`、`docs/README.md`、`docs/images/`，之後新增的也算

Unity 的 `Main.unity`、`ProjectSettings/`、`Packages/manifest.json` 在 `unity/` 裡，屬於 VR 端負責的資料夾；主場景只由 VR 端負責人修改（第 7 節）。

1. 先在群組說「我要改 X」。
2. 在自己的分支修改。**PROTOCOL.md 的變動原則上和對應的程式放在同一個 PR**；如果兩端都要跟著改（例如 Unity 和樹莓派都要照新規則實作），可以先單獨開協定的 PR，合併後兩端再各自實作。
3. PR 模板勾選「協定有變動」。**改到共用檔案的 PR 一定要對方 Approve 才能合併**；改到 `PROTOCOL.md` 的 PR 只由開 PR 的人合併（見 3.6）。
4. 合併後，對方把 `dev` 合進自己的分支（第 4 節），並更新自己那一端的程式。

---

## 9. 遇到衝突（merge conflict）

`git merge dev` 或 `git pull` 時看到：

```
CONFLICT (content): Merge conflict in <檔案>
Automatic merge failed; fix conflicts and then commit the result.
```

先執行 `git status`，標示 `both modified` 的就是衝突的檔案。

### 文字檔（`.cs`、`.py`、`.ino`、`.md` …）

用 VS Code 開啟衝突的檔案，會看到：

```
<<<<<<< HEAD
你分支上的版本
=======
dev 上的版本
>>>>>>> dev
```

留下正確的內容，刪掉 `<<<<<<<`、`=======`、`>>>>>>>` 三行標記。VS Code 上方有 Accept Current / Accept Incoming / Accept Both 按鈕可以用。改完後：

```bash
git add <檔案>
git commit --no-edit
git push
```

### Unity 場景、prefab

**不要手動合併。** 選一邊的版本，再到 Unity 裡把另一邊的修改重做一次：

```bash
git checkout --theirs -- <檔案>   # 採用 dev 的版本
# 或
git checkout --ours -- <檔案>     # 採用你自己分支的版本
git add <檔案>
git commit --no-edit
```

在自己的 feature 分支上執行 `git merge dev` 時，`--ours` 是自己的分支、`--theirs` 是 `dev`。

### 搞不定的時候

```bash
git merge --abort
```

這會回到合併前的狀態，什麼都不會遺失。然後找對方一起看。

---

## 10. 救命指令

| 狀況 | 怎麼做 |
|---|---|
| 某個檔案改壞了，想回到上次 commit 的樣子 | `git restore <檔案>`（⚠️ 修改會直接消失，無法復原） |
| `git add` 加錯檔案（還沒 commit） | `git restore --staged <檔案>` |
| commit 訊息打錯（還沒 push） | `git commit --amend -m "<新訊息>"` |
| commit 漏了檔案（還沒 push） | `git add <檔案>`，再 `git commit --amend --no-edit` |
| 在錯的分支上寫了程式（還沒 commit），要搬到**新**分支 | `git switch -c <新分支>`，未 commit 的修改會一起帶過去 |
| 在錯的分支上寫了程式（還沒 commit），要搬到**已存在的**分支 | `git stash` → `git switch <正確分支>` → `git stash pop` |
| 不小心直接 commit 在 `dev` 上（還沒 push） | 見下方 |
| commit 了大檔案或密碼（還沒 push） | `git reset --soft HEAD~1`，把檔案移出或加進 `.gitignore`，再重新 commit |
| 已經 push 的 commit 有問題 | 直接再做一個修正的 commit。**不要**改歷史 |
| 已經 push 了密碼或大檔案 | 先停手，在群組討論；密碼直接換掉 |
| `git push` 被拒絕（rejected） | 先 `git pull`，再 `git push` |
| 合併到一半想放棄 | `git merge --abort` |
| 想看分支和歷史 | `git log --oneline --graph --all` |

**不小心直接 commit 在 `dev` 上（還沒 push）：**

```bash
git branch feature/<新分支名>     # 先把這些 commit 存到新分支
git reset --keep origin/dev       # dev 退回 GitHub 上的狀態
git switch feature/<新分支名>     # 到新分支繼續工作
```

---

## 11. 里程碑與版本標籤

| 標籤 | 日期 | 條件 |
|---|---|---|
| `v0.1` | 11/26 | 端到端打通：開局握手 → 倒數 → 實體 TM1637 和 VR 同步顯示秒數；定稿報告 |
| `v0.5` | 12/3 | 判斷點：關掉摩斯碼和結尾，一局能從頭玩到尾，點矩陣／同步鎖／按鈕／拔線在實體硬體上可解，連玩 3 局不斷線（通過後再加結尾、摩斯碼和選做） |
| `v0.9` | 12/13 | 整合測試完成、demo 影片 |
| `v1.0-submission` | 12/14 18:00 前 | 繳交版本 |

到達里程碑時，把 `dev` 合併進 `main`：

1. GitHub 開 PR：**base 選 `main`**，compare 選 `dev`，標題寫 `release: v0.5`。
2. 兩人各自 `git pull` 並實際跑一次系統。開 PR 的人在 PR 裡寫測試結果，**對方 Approve 後才合併**（GitHub 上開 PR 的人不能 Approve 自己的 PR，所以由對方 Approve、開 PR 的人寫測試結果，代表兩人都確認過）。
3. 合併後打標籤。**標籤推上去之後不要移動或刪除**：`protect-release-tags` 在 Ruleset 啟用後才會強制執行，啟用前也請自己遵守。打之前先確認目前在剛合併的 commit 上：

   ```bash
   git switch main
   git pull
   git log --oneline -1          # 應該是「Merge pull request … from …/dev」
   git tag -a v0.5 -m "核心完成、通過判斷點"
   git push origin v0.5
   ```

4. 回到 `dev` 繼續開發：`git switch dev`。

---

## 12. 繳交與截止

- 繳交前照 [docs/SUBMISSION_CHECKLIST.md](docs/SUBMISSION_CHECKLIST.md) 逐項檢查。
- 繳交前把 repo 的預設分支改回 `main`：Settings → General → Default branch。
- **12/14（一）18:00 之後不再 push 到 `main`。** `v1.0-submission` 標籤推上去之後**不要移動或刪除**：`protect-release-tags` 在 Ruleset 啟用後才會強制執行，啟用前也請勿移動或刪除繳交標籤。
- 之後想繼續開發（例如當作品集），另開分支，例如 `post-submission`。

---

## 13. Discord 通知

GitHub 上的動態會由 `.github/workflows/discord-notify.yml` 自動發到 Discord。只有需要處理的人會被 @，自己做的動作不會通知自己。

| 頻道 | 會收到什麼 | 通知設定 |
|---|---|---|
| `#github-pr` | 開 PR（@ reviewer）、review 結果（@ PR 作者）、PR 留言（@ 對方）、PR 合併或關閉、每天 21:00 的待處理 PR 提醒、⚠️ 直接 push 到 `dev`／`main` 的警告、版本標籤公告 | 所有訊息 |
| `#github-commits` | 每次 push 的 commit 清單、新分支、⚠️ commit 訊息不符合格式（@ push 的人） | 只有 @提及 |

- **每天 21:00 的提醒**：開了超過 24 小時還沒人 review 的 PR 會 @ reviewer；Approve 超過 24 小時還沒合併的 PR 會 @ PR 作者。沒有待處理的 PR 就不發訊息。GitHub 的排程在尖峰時段可能晚幾分鐘。
- **想立刻檢查一次**：GitHub → Actions → Discord 通知 → Run workflow。
- **只有包含這個 workflow 的分支才會發 push 通知。** 比較舊的分支先 `git merge dev`（第 4 節）就會開始通知。
- **通知沒出現**：到 GitHub 的 Actions 頁面點開這次執行，看紀錄裡的錯誤訊息。

### 設定（repo 擁有者做一次）

repo → Settings → Secrets and variables → Actions：

| 類型 | 名稱 | 內容 |
|---|---|---|
| Secret | `DISCORD_WEBHOOK_PR` | `#github-pr` 頻道的 Webhook 網址 |
| Secret | `DISCORD_WEBHOOK_COMMITS` | `#github-commits` 頻道的 Webhook 網址 |
| Variable | `DISCORD_USER_MAP` | GitHub 帳號對 Discord 使用者 ID 的 JSON，例如 `{"帳號A": "1234…", "帳號B": "5678…"}` |

- Webhook 網址等於頻道的發文權限，**只能放在 Secret**，不要寫進任何檔案或貼到聊天裡。外洩的話就在 Discord 刪掉重建。
- Discord 使用者 ID：Discord 設定 → 進階 → 開啟「開發者模式」，在頭像上按右鍵 →「複製使用者 ID」。
- 開發期間 repo 的預設分支設為 `dev`，因為每日提醒的排程只會在預設分支執行。繳交前改回 `main`（第 12 節）。

---

## 14. 第一次練習：用這份文件走一次流程

**repo 擁有者：**

```bash
git switch dev
git pull
git switch -c docs/git-workflow
# 把 CONTRIBUTING.md 放到 repo 根目錄
git status
git add CONTRIBUTING.md
git commit -m "docs: 新增 Git 協作流程與規範"
git push -u origin docs/git-workflow
```

然後到 GitHub 開 PR（**base: `dev`**），Reviewers 選組員。

**組員：** 讀完這份文件，到 PR 的 Files changed 頁面 Approve。有不同意的規則就直接留言，討論後修改。

**repo 擁有者：** Merge pull request → Create a merge commit → Confirm merge（不要按 Delete branch）。

**組員接著練習一次：**

```bash
git switch dev
git pull
git switch -c docs/member-info
# 在 README.md「成員分工」填上自己的姓名、學號
git add README.md
git commit -m "docs: 補上成員資料"
git push -u origin docs/member-info
```

開 PR（base: `dev`），由 repo 擁有者 review 並合併。

兩個人都完成之後，最後都執行：

```bash
git switch dev
git pull
git log --oneline --graph --all
```

應該會看到兩條分支合併回 `dev` 的線，而且兩個人都有 commit 紀錄。
