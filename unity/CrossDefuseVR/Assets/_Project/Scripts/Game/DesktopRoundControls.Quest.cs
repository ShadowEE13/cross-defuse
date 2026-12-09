using TMPro;
using UnityEngine;
using UnityEngine.UI;
using UnityEngine.XR.Interaction.Toolkit.UI;

public sealed partial class DesktopRoundControls
{
    private Canvas questPanel;
    private TextMeshProUGUI questStatus;
    private Button questStart;
    private Button questReset;
    private Button questConfirm;
    private Button questCancel;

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
        var rect = (RectTransform)panel.transform;
        rect.SetParent(camera.transform, false);
        rect.localPosition = new Vector3(-0.28f, 0.45f, 1.3f);
        rect.localScale = Vector3.one * 0.0014f;
        rect.sizeDelta = new Vector2(420f, 176f);
        questPanel = panel.GetComponent<Canvas>();
        questPanel.renderMode = RenderMode.WorldSpace;
        questPanel.worldCamera = camera;
        var background = panel.GetComponent<Image>();
        background.color = new Color(0.025f, 0.045f, 0.075f, 0.96f);
        background.raycastTarget = false;

        questStatus = AddQuestLabel(rect, "Status", new Vector2(0f, 32f),
            new Vector2(388f, 82f), 24f);
        questStart = AddQuestButton(rect, "Start", -100f, () => Request(RoundAction.Start));
        questReset = AddQuestButton(rect, "Reset", 100f, () => Request(RoundAction.Reset));
        questConfirm = AddQuestButton(rect, "Confirm", -100f, ConfirmRequest);
        questCancel = AddQuestButton(rect, "Cancel", 100f, () => pendingConfirmation = RoundAction.None);
    }

    private void Update()
    {
        if (questPanel == null)
            return;

        // 確認畫面沿用桌面版的狀態和送出方法，兩邊的復位規則一致。
        bool confirming = pendingConfirmation != RoundAction.None;
        string status = GetStatus();
        if (confirming)
            status = PhysicalResetInstructions;
        else if (server.Stage == "SYNC" && server.IsConnected)
        {
            string knob = server.PotPosition.HasValue ? $"{server.PotPosition.Value * 9f / 100f:0.0}" : "--";
            status = $"Knob: {knob}   Target: {server.PotTarget?.ToString() ?? "--"}\nLever: {server.LeverPosition * 9f / 100f:0.0} / 9";
        }

        float statusFontSize = confirming ? 21f : 24f;
        if (questStatus.fontSize != statusFontSize)
            questStatus.fontSize = statusFontSize;
        if (questStatus.text != status)
            questStatus.text = status;

        questStart.gameObject.SetActive(!confirming);
        questReset.gameObject.SetActive(!confirming);
        questConfirm.gameObject.SetActive(confirming);
        questCancel.gameObject.SetActive(confirming);
        questStart.interactable = server.CanStartRound;
        questReset.interactable = server.CanResetRound;
        questConfirm.interactable = pendingConfirmation == RoundAction.Start
            ? server.CanStartRound
            : server.CanResetRound;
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
