"""Cross Defuse 樹莓派遊戲伺服器。

模組分工：
- protocol：一行文字指令的解析與組字串
- links：UDP（PC）與 USB Serial（Arduino、MAX78000）連線
- game：遊戲狀態機（只有邏輯，不碰網路和序列埠）
"""

__version__ = "0.1.0"
