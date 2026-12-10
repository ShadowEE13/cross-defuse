using UnityEngine;

// 在電腦畫面顯示倒數連線狀態和 Start／Reset 按鈕。
// RequireComponent 讓 Unity 確保同一個物件上有負責收送指令的 ServerCountdown。
[RequireComponent(typeof(ServerCountdown))]
public sealed partial class DesktopRoundControls : MonoBehaviour
{
    private const string PhysicalResetInstructions =
        "Reconnect any removed wires. If the key box opened, turn the key OFF, put it back and close the door.";

    // enum 定義有限的選項。None 表示沒有動作，Start 表示開局，Reset 表示重設。
    private enum RoundAction
    {
        None,
        Start,
        Reset
    }

    // 存放同一個物件上的 ServerCountdown 元件。介面透過它查狀態、排入開局或重設指令。
    private ServerCountdown server;
    // 存放正在等玩家確認的動作。None 時顯示一般按鈕，Start 或 Reset 時顯示確認畫面。
    private RoundAction pendingConfirmation;
    // 存放開啟自動換行的文字樣式，建立後給狀態文字和確認提示共用。
    private GUIStyle wrappedLabel;

    private void Awake()
    {
        // Awake 是 Unity 初始化時呼叫的方法。GetComponent 從同一個物件取得指定型別的元件。
        server = GetComponent<ServerCountdown>();
        // 倒數跟著頭走，電腦接頭盔（Link）和頭盔單機版都一樣，所以不分平台都移到視野下緣。
        PlaceCountdown();
        if (Application.platform == RuntimePlatform.Android)
            CreateQuestPanel();
    }

    // 元件停用時清掉待確認的動作，下次啟用會從一般按鈕畫面開始。
    private void OnDisable()
    {
        pendingConfirmation = RoundAction.None;
    }

    // Unity 會呼叫 OnGUI 繪製這個介面和處理按鈕輸入，同一幀可能因不同 GUI 事件呼叫多次。
    private void OnGUI()
    {
        if (Application.platform == RuntimePlatform.Android)
            return;

        // margin 是畫面邊距，單位為像素。const 表示數值固定。
        const float margin = 16f;
        // width 存放面板寬度。Mathf.Min 取兩個值中較小的，最多 340 像素，窄視窗則保留左右邊距。
        float width = Mathf.Min(340f, Screen.width - margin * 2);
        if (width <= 0)
            return;

        // 第一次需要顯示文字時，複製 Unity 的預設標籤樣式。{ wordWrap = true } 是物件初始化語法。
        if (wrappedLabel == null)
            wrappedLabel = new GUIStyle(GUI.skin.label) { wordWrap = true };

        // confirming 表示目前是否正在等玩家確認。!= 是不等於。
        bool confirming = pendingConfirmation != RoundAction.None;
        // panel 存放面板的左上座標和寬高。var 讓 C# 由右邊推斷型別是 Rect。
        // 確認畫面和同步鎖需要多幾行文字，因此面板高度會隨顯示內容調整。
        float height = 72f;
        if (confirming)
            height = 160f;
        else if (server.Stage == "SYNC")
            height = 164f;
        else if (server.Stage == "UNLOCK")
            height = 108f;

        var panel = new Rect(margin, margin, width, height);
        // BeginArea 到 EndArea 之間的介面元素會排在這個面板裡。
        GUILayout.BeginArea(panel, GUI.skin.box);
        GUILayout.Label(GetStatus(), wrappedLabel);
        if (confirming)
            DrawConfirmation();
        else
        {
            DrawControls();
            if (server.Stage == "SYNC")
                DrawSyncControls();
            else if (server.Stage == "UNLOCK")
                DrawUnlockControls();
        }
        GUILayout.EndArea();
    }

    // 依順序檢查連線、是否等 ACK，以及能否開局，回傳要顯示的狀態文字。
    private string GetStatus()
    {
        if (!server.IsConnected)
            return "Waiting for server...";
        if (server.IsCommandPending)
            return "Waiting for server reply...";
        switch (server.Stage)
        {
            case "IDLE":
                return "Ready to start";
            case "EXPLORE":
                return $"Explore: find the clue and exit  |  Strikes: {server.StrikeCount}";
            case "SYNC":
                return "Sync lock: align the knob and lever";
            case "DEFUSE":
                return "Sync unlocked: pull the correct wire";
            case "UNLOCK":
                return server.IsUnlockLeverPulled
                    ? "Exit lever pulled: opening the key box..."
                    : "Exit lever unlocked: pull it down";
            case "FINAL":
                return "Key box open: turn the key ON";
            case "OVER":
                return server.RoundResult ?? "Round over: waiting for result...";
            default:
                return "Round in progress";
        }
    }

    private void DrawSyncControls()
    {
        // 旋鈕目標和實體旋鈕的指針只畫在 VR 門上（SyncDial），讓 VR 玩家讀給實體玩家聽。
        // 電腦畫面不顯示，避免旁邊的實體玩家直接看到答案。拉桿目標由實體 LCD 顯示。
        GUILayout.Label("Knob target and pointer: on the VR door", wrappedLabel);

        // Slider 使用與封包相同的 0～100，畫面把它換算成 0～9 的刻度。
        GUILayout.Label($"Lever: {server.LeverPosition * 9f / 100f:0.0} (0–9)", wrappedLabel);
        bool wasEnabled = GUI.enabled;
        GUI.enabled = wasEnabled && server.CanMoveLever;
        float position = GUILayout.HorizontalSlider(server.LeverPosition, 0f, 100f);
        GUI.enabled = wasEnabled;
        if (server.CanMoveLever)
            server.SetLeverPosition(Mathf.RoundToInt(position));
    }

    private void DrawUnlockControls()
    {
        // 沒戴頭盔測試或 VR 抓不到拉桿時的備用鍵，效果跟在 VR 裡把出口拉桿拉到底一樣。
        if (DrawButton("Pull exit lever", server.CanPullUnlockLever))
            server.SetUnlockPull(100);
    }

    // 把 Start、Reset 排在同一列。按鈕可用性由 ServerCountdown 提供，點擊後交給 Request。
    private void DrawControls()
    {
        GUILayout.BeginHorizontal();
        if (DrawButton("Start", server.CanStartRound))
            Request(RoundAction.Start);
        if (DrawButton("Reset", server.CanResetRound))
            Request(RoundAction.Reset);
        GUILayout.EndHorizontal();
    }

    // 提示玩家把拔掉的線插回去；有開過鑰匙盒時，鑰匙轉回 OFF、放回盒裡並把小門關好（PROTOCOL 4.8）。
    // 回到 IDLE 或收到 GAME_START 時門鎖就會鎖上，門沒關好會鎖不進門勾。
    private void DrawConfirmation()
    {
        GUILayout.Label(
            PhysicalResetInstructions,
            wrappedLabel);

        // canConfirm 存放確認按鈕能不能按。根據原本按的是 Start 或 Reset，重新查看對應的可用條件。
        bool canConfirm = pendingConfirmation == RoundAction.Start ? server.CanStartRound : server.CanResetRound;
        GUILayout.BeginHorizontal();
        // && 會先檢查有沒有按下 Confirm，按下才呼叫 Send。true 表示玩家確認已復位。
        // 指令成功排入傳送才清掉確認畫面。按 Cancel 則直接清掉待確認動作。
        if (DrawButton("Confirm", canConfirm))
            ConfirmRequest();
        if (DrawButton("Cancel", true))
            pendingConfirmation = RoundAction.None;
        GUILayout.EndHorizontal();
    }

    private void ConfirmRequest()
    {
        if (pendingConfirmation != RoundAction.None && Send(pendingConfirmation, true))
            pendingConfirmation = RoundAction.None;
    }

    // action 存放玩家剛點的動作。需要復位確認時先記住它，等 Confirm 再送。
    // 可直接執行時傳 false，表示沒有經過玩家確認。
    private void Request(RoundAction action)
    {
        if (server.RequiresPhysicalResetConfirmation)
            pendingConfirmation = action;
        else
            Send(action, false);
    }

    // action 決定呼叫 TryStartRound 還是 TryResetRound。physicalResetConfirmed 記錄玩家是否按了 Confirm。
    // 回傳 true 代表 ServerCountdown 已將指令排入傳送，稍後由它的 Update 送出 UDP 封包。
    private bool Send(RoundAction action, bool physicalResetConfirmed)
    {
        return action == RoundAction.Start
            ? server.TryStartRound(physicalResetConfirmed)
            : server.TryResetRound(physicalResetConfirmed);
    }

    // label 存放按鈕文字，allowed 存放這一顆按鈕是否允許操作。回傳值表示這次有沒有點擊。
    private static bool DrawButton(string label, bool allowed)
    {
        // wasEnabled 存放畫這顆按鈕前的 GUI 啟用狀態。畫完恢復，避免影響後面的按鈕。
        bool wasEnabled = GUI.enabled;
        GUI.enabled = wasEnabled && allowed;
        // pressed 存放按鈕在這次 GUI 事件中是否被點擊。按鈕高度為 30 像素。
        bool pressed = GUILayout.Button(label, GUILayout.Height(30f));
        GUI.enabled = wasEnabled;
        return pressed;
    }
}
