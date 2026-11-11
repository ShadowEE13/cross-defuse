# rpi-server/：樹莓派遊戲伺服器

負責倒數計時、失誤次數、每局隨機屬性，並轉發 PC 與 Arduino / MAX78000 之間的訊息。指令格式見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md)。

## 環境

| 項目 | 版本 |
|---|---|
| Raspberry Pi 型號 | TODO |
| OS | TODO（例如 Raspberry Pi OS Bookworm 64-bit） |
| Python | TODO |

## 安裝與執行

```bash
cd rpi-server
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
cp config.example.yaml config.yaml
python server.py
```

Raspberry Pi OS Bookworm 之後不允許直接用 pip 把套件裝進系統 Python，所以要先建立虛擬環境（venv）。

## 設定檔

`config.yaml` 存放序列埠與網路設定，**不會被 commit**（已列在 `.gitignore`）。新增設定項目時，記得同步更新 `config.example.yaml`。

選做模組（語音迷宮、摩斯閃光）的開關在 `features`：沒做完或不穩定就設成 `false`，樹莓派會用 `MODULES` 指令通知各端這局不啟用它（見 [protocol/PROTOCOL.md](../protocol/PROTOCOL.md) 第 3 節）。

查詢序列埠：

```bash
ls /dev/serial/by-id/
```

用 `/dev/serial/by-id/...` 的路徑比 `/dev/ttyACM0` 穩定，不會因為插拔順序不同而讓 Arduino 和 MAX78000 對調。

## 檔案

| 檔案 | 說明 |
|---|---|
| `server.py` | 主程式（TODO） |
| `requirements.txt` | Python 套件 |
| `config.example.yaml` | 設定檔範本 |
