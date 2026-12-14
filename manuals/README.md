# manuals/：炸彈手冊

最後的設計沒有另外做紙本或 PDF 手冊：

| 規則 | 給誰看 | 形式 | 來源 |
|---|---|---|---|
| 按鈕規則（序號、燈色） | VR 玩家 | 密室房間 1 牆上的線索牌（平台停在線索格上才出現） | [puzzle-rules.md](puzzle-rules.md)「①」 |
| 同步鎖 | 兩人 | 實體 SG90 刻度貼紙＋LCD；VR 出口門旁牆上的刻度盤 | [puzzle-rules.md](puzzle-rules.md)「同步鎖」 |
| 拔線表 | VR 玩家 | 房間 2 後牆上的拔線表 | [puzzle-rules.md](puzzle-rules.md)「拔線」 |

- 實體玩家不需要手冊：地圖、序號、燈色、拉桿目標都顯示在炸彈盒上，規則只有 VR 玩家看得到，兩人一定要講話。
- 規則表寫死在 Unity（`unity/CrossDefuseVR/Assets/_Project/Scripts/Game/PuzzleClues.cs`）和 [puzzle-rules.md](puzzle-rules.md)；修改規則時，同一個 PR 要一起改這兩邊和樹莓派的 `puzzles.py`。
