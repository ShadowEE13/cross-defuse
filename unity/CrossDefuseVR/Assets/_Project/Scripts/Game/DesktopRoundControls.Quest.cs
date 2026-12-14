using TMPro;
using UnityEngine;
using UnityEngine.UI;
using UnityEngine.XR.Interaction.Toolkit.UI;

public sealed partial class DesktopRoundControls
{
    // 頭盔畫面的位置都是相機的區域座標，單位公尺：x 往右、y 往上、z 往前。
    // 刻度盤和牌子在正前方，遊戲中的倒數和提示放在視野下緣，看牌子時不會被蓋到。
    // 倒數約在視線下方 17°，提示列約在下方 21°。z 取 1 公尺，比牌子（約 1.5 公尺）近，不會被牌子擋住。
    private static readonly Vector3 CountdownPosition = new Vector3(0f, -0.31f, 1f);
    private const float CountdownFontSize = 0.9f;
    // 待機、結束和斷線時的完整面板，位置和大小沿用原本的左上方。
    private static readonly Vector3 FullPanelPosition = new Vector3(-0.28f, 0.45f, 1.3f);
    private static readonly Vector2 FullPanelSize = new Vector2(420f, 176f);
    private const float FullPanelScale = 0.0014f;
    // 遊戲中只留一行提示＋失誤次數，寬度跟著文字長度調整。
    private static readonly Vector3 HudPanelPosition = new Vector3(0f, -0.39f, 1f);
    private const float HudPanelHeight = 40f;
    private const float HudPanelPadding = 32f;
    private const float HudPanelScale = 0.0012f;
    private const float HudFontSize = 22f;
    // 密室版：靠牆時倒數和面板會被牆擋住。沿著視線量到牆的距離，太近就拉到牆前 WallMargin 的地方，
    // 同時等比例縮小，看起來一樣大；最多縮到原本距離的 MinWallFraction。
    private const float WallMargin = 0.08f;
    private const float MinWallFraction = 0.3f;

    private Canvas questPanel;
    private RectTransform questPanelRect;
    private Image questBackground;
    private TextMeshProUGUI questStatus;
    private Button questStart;
    private Button questReset;
    private Button questConfirm;
    private Button questCancel;
    // 目前排版是不是遊戲中的單行提示。null 表示還沒排過。
    private bool? questHudLayout;
    // 倒數和面板沒有靠牆時的位置、大小（SetQuestLayout、PlaceCountdown 設定），LateUpdate 依牆的距離調整。
    private Camera hudCamera;
    private Vector3 countdownScale = Vector3.one;
    private Vector3 questNominalPosition;
    private Vector3 questNominalScale = Vector3.one;

    // 倒數文字就是這個物件本身（Main Camera 的子物件）。場景裡的位置會被這裡蓋掉，要調位置改上面的常數。
    private void PlaceCountdown()
    {
        transform.localPosition = CountdownPosition;
        GetComponent<TextMeshPro>().fontSize = CountdownFontSize;
        hudCamera = GetComponentInParent<Camera>();
        countdownScale = transform.localScale;
    }

    private void LateUpdate()
    {
        if (hudCamera == null)
            return;

        FitInFrontOfWalls(transform, CountdownPosition, countdownScale);
        if (questPanel != null && questHudLayout.HasValue)
            FitInFrontOfWalls(questPanelRect, questNominalPosition, questNominalScale);
    }

    // item 是相機的子物件。沒有密室或前面沒有牆時，位置、大小就是原本的值。
    private void FitInFrontOfWalls(Transform item, Vector3 localPosition, Vector3 localScale)
    {
        float wanted = localPosition.magnitude;
        if (wanted <= 0f)
            return;

        Transform view = hudCamera.transform;
        Vector3 direction = view.TransformDirection(localPosition / wanted);
        float clear = EscapeRoom.ClearDistance(view.position, direction, wanted + WallMargin) - WallMargin;
        float fraction = Mathf.Clamp(clear / wanted, MinWallFraction, 1f);
        item.localPosition = localPosition * fraction;
        item.localScale = localScale * fraction;
    }

    private void CreateQuestPanel()
    {
        Camera camera = GetComponentInParent<Camera>();
        if (camera == null)
        {
            Debug.LogError("Quest round controls need a parent camera.", this);
            return;
        }

        // 使用場景已有的 XR UI Input Module，控制器瞄準後用扳機點按。
        var panel = new GameObject("Quest Round Controls", typeof(RectTransform), typeof(Canvas),
            typeof(TrackedDeviceGraphicRaycaster), typeof(Image));
        questPanelRect = (RectTransform)panel.transform;
        questPanelRect.SetParent(camera.transform, false);
        questPanel = panel.GetComponent<Canvas>();
        questPanel.renderMode = RenderMode.WorldSpace;
        questPanel.worldCamera = camera;
        questBackground = panel.GetComponent<Image>();
        questBackground.raycastTarget = false;

        questStatus = AddQuestLabel(questPanelRect, "Status", new Vector2(0f, 32f),
            new Vector2(388f, 82f), 24f);
        questStart = AddQuestButton(questPanelRect, "Start", -100f, () => Request(RoundAction.Start));
        questReset = AddQuestButton(questPanelRect, "Reset", 100f, () => Request(RoundAction.Reset));
        questConfirm = AddQuestButton(questPanelRect, "Confirm", -100f, ConfirmRequest);
        questCancel = AddQuestButton(questPanelRect, "Cancel", 100f, () => pendingConfirmation = RoundAction.None);
        SetQuestLayout(false);
    }

    private void Update()
    {
        if (questPanel == null)
            return;

        // 確認畫面沿用桌面版的狀態和送出方法，兩邊的復位規則一致。
        bool confirming = pendingConfirmation != RoundAction.None;
        // 遊戲中（EXPLORE～FINAL）而且連線正常時縮成一行；斷線時回到完整面板顯示等待伺服器。
        bool hud = !confirming && server.IsConnected && IsRoundStage(server.Stage);
        SetQuestLayout(hud);

        string status;
        if (confirming)
            status = PhysicalResetInstructions;
        else if (hud)
            status = GetHudLine();
        else
            status = GetStatus();

        float statusFontSize = confirming ? 21f : hud ? HudFontSize : 24f;
        if (questStatus.fontSize != statusFontSize)
            questStatus.fontSize = statusFontSize;
        if (questStatus.text != status)
        {
            questStatus.text = status;
            if (hud)
                FitHudWidth(status);
        }

        // Start、Reset 只在完整面板出現（待機、結束、斷線），遊戲中不會誤按。
        questStart.gameObject.SetActive(!confirming && !hud);
        questReset.gameObject.SetActive(!confirming && !hud);
        questConfirm.gameObject.SetActive(confirming);
        questCancel.gameObject.SetActive(confirming);
        questStart.interactable = server.CanStartRound;
        questReset.interactable = server.CanResetRound;
        questConfirm.interactable = pendingConfirmation == RoundAction.Start
            ? server.CanStartRound
            : server.CanResetRound;
    }

    private static bool IsRoundStage(string stage)
    {
        return stage == "EXPLORE" || stage == "SYNC" || stage == "DEFUSE" || stage == "UNLOCK" || stage == "FINAL";
    }

    // 遊戲中的單行提示。旋鈕目標和指針已經畫在刻度盤上，這裡不再顯示數字。
    private string GetHudLine()
    {
        string hint;
        switch (server.Stage)
        {
            case "EXPLORE":
                hint = "Explore: find the clue and exit";
                break;
            case "SYNC":
                hint = "Sync: align the knob and lever";
                break;
            case "DEFUSE":
                // 密室版：拔線表在門後的房間 2。
                hint = EscapeRoom.IsActive ? "Defuse: enter Room 02, read the wire table" : "Defuse: pull the correct wire";
                break;
            case "UNLOCK":
                hint = server.IsUnlockLeverPulled ? "Exit lever pulled"
                    : EscapeRoom.IsActive ? "Cage open: pull the exit lever down" : "Pull the exit lever down";
                break;
            default:
                hint = "Key box open: turn the key ON";
                break;
        }

        return $"{hint}  |  Strikes: {server.StrikeCount}";
    }

    // 切換完整面板和單行提示的位置、大小。只有排版改變時才重設，避免每幀改 RectTransform。
    private void SetQuestLayout(bool hud)
    {
        if (questHudLayout == hud)
            return;

        questHudLayout = hud;
        RectTransform statusRect = questStatus.rectTransform;
        if (hud)
        {
            questNominalPosition = HudPanelPosition;
            questNominalScale = Vector3.one * HudPanelScale;
            questPanelRect.localPosition = questNominalPosition;
            questPanelRect.localScale = questNominalScale;
            questBackground.color = new Color(0.025f, 0.045f, 0.075f, 0.8f);
            questStatus.textWrappingMode = TextWrappingModes.NoWrap;
            statusRect.anchoredPosition = Vector2.zero;
            // 寬度先給完整面板的寬，換成單行文字時由 FitHudWidth 依文字長度調整。
            questPanelRect.sizeDelta = new Vector2(FullPanelSize.x, HudPanelHeight);
            statusRect.sizeDelta = questPanelRect.sizeDelta;
            // 讓下一次 Update 一定重寫文字並量寬度。
            questStatus.text = string.Empty;
        }
        else
        {
            questNominalPosition = FullPanelPosition;
            questNominalScale = Vector3.one * FullPanelScale;
            questPanelRect.localPosition = questNominalPosition;
            questPanelRect.localScale = questNominalScale;
            questPanelRect.sizeDelta = FullPanelSize;
            questBackground.color = new Color(0.025f, 0.045f, 0.075f, 0.96f);
            questStatus.textWrappingMode = TextWrappingModes.Normal;
            statusRect.anchoredPosition = new Vector2(0f, 32f);
            statusRect.sizeDelta = new Vector2(388f, 82f);
        }
    }

    // 單行提示的底板寬度＝文字寬度＋左右邊距，短提示不會留一大塊空白。
    private void FitHudWidth(string line)
    {
        float width = questStatus.GetPreferredValues(line).x + HudPanelPadding;
        questPanelRect.sizeDelta = new Vector2(width, HudPanelHeight);
        questStatus.rectTransform.sizeDelta = questPanelRect.sizeDelta;
    }

    private Button AddQuestButton(RectTransform parent, string caption, float x, UnityEngine.Events.UnityAction action)
    {
        var item = new GameObject(caption, typeof(RectTransform), typeof(Image), typeof(Button));
        var rect = (RectTransform)item.transform;
        rect.SetParent(parent, false);
        rect.anchoredPosition = new Vector2(x, -48f);
        rect.sizeDelta = new Vector2(178f, 54f);
        var image = item.GetComponent<Image>();
        image.color = new Color(0.2f, 0.42f, 0.58f);
        var button = item.GetComponent<Button>();
        button.targetGraphic = image;
        button.navigation = new Navigation { mode = Navigation.Mode.None };
        // 先播點擊聲（GameFeedback，美術包 ②），再執行按鈕的動作。
        button.onClick.AddListener(GameFeedback.PlayClick);
        button.onClick.AddListener(action);
        AddQuestLabel(rect, caption, Vector2.zero, rect.sizeDelta, 26f).text = caption;
        return button;
    }

    private TextMeshProUGUI AddQuestLabel(RectTransform parent, string name, Vector2 position, Vector2 size, float fontSize)
    {
        var item = new GameObject(name, typeof(RectTransform), typeof(TextMeshProUGUI));
        var rect = (RectTransform)item.transform;
        rect.SetParent(parent, false);
        rect.anchoredPosition = position;
        rect.sizeDelta = size;
        var label = item.GetComponent<TextMeshProUGUI>();
        label.font = GetComponent<TextMeshPro>().font;
        label.fontSize = fontSize;
        label.alignment = TextAlignmentOptions.Center;
        label.raycastTarget = false;
        return label;
    }

    private void OnDestroy()
    {
        if (questPanel != null)
            Destroy(questPanel.gameObject);
    }
}
