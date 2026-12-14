using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 由 VrSyncLever 在執行時加到 SyncLock 上，不用改場景。
// 在拉桿後方建一扇門，門上是同步鎖的 0～9 刻度盤：旋鈕目標（CFG,SYNC 的第一個數字）用橘色標出，
// 紅色指針跟著實體旋鈕的 POT 轉。刻度和實體 SG90 用同一套：0 在左、9 在右，每格 20°（PROTOCOL 4.6）。
// 門只在 SYNC 出現；同步鎖解開（DEFUSE）就當作門打開，讓出位置給拔線表。
public sealed class SyncDial : MonoBehaviour
{
    // 刻度盤圓心相對 SyncLock（拉桿支點）的位置：往上 0.55 m、往前 0.9 m，拉桿在門的前面。
    // 換算成平台中心是 (0, 1.5, 1.55)。SyncLock 降低後把門抬高，刻度 0～9 高過拉桿頂端，看刻度時拉桿不會擋住。
    private static readonly Vector3 DialOffset = new Vector3(0f, 0.55f, 0.9f);
    // 密室版：拉桿在牆上的控制台，刻度盤貼在控制台上方的牆上（支點往上 0.6 m、往牆 0.27 m，門板背面貼齊牆面）。
    private static readonly Vector3 WallDialOffset = new Vector3(0f, 0.6f, 0.27f);
    private const int Steps = 9;
    private const float DegreesPerStep = 20f;
    private const float TickRadius = 0.29f;
    private const float LabelRadius = 0.38f;
    private const float NeedleLength = 0.26f;
    private const float LabelHeight = 0.06f;
    private const float TargetLabelHeight = 0.085f;
    // 指針追上 POT 的速度。POT 約每 200 ms 更新一次，平滑後轉起來比較順。
    private const float NeedleSmoothing = 12f;

    private static readonly Vector3 TickSize = new Vector3(0.012f, 0.05f, 0.008f);
    private static readonly Vector3 TargetTickSize = new Vector3(0.022f, 0.09f, 0.008f);
    private static readonly Color PanelColor = new Color(0.025f, 0.04f, 0.065f);
    private static readonly Color TickColor = new Color(0.85f, 0.88f, 0.92f);
    private static readonly Color TargetColor = new Color(1f, 0.72f, 0.2f);
    private static readonly Color NeedleColor = new Color(0.95f, 0.22f, 0.16f);
    private static readonly Color HubColor = new Color(0.16f, 0.17f, 0.2f);

    private ServerCountdown server;
    private MaterialPropertyBlock paint;
    private GameObject door;
    private Transform needlePivot;
    private Transform[] ticks;
    private Renderer[] tickRenderers;
    private TextMeshPro[] labels;
    private TextMeshPro title;
    // 目前畫出來的旋鈕目標。0 表示還沒收到 CFG,SYNC，-1 表示還沒畫過。
    private int shownTarget = -1;
    // 指針目前畫在的 0～100，以及上一幀有沒有顯示指針。
    private float needleValue;
    private bool needleShown;

    public void Initialize(ServerCountdown countdown)
    {
        server = countdown;
        paint = new MaterialPropertyBlock();
        // 跟倒數文字用同一個字型。
        BuildDoor(server.GetComponent<TextMeshPro>().font);
        door.SetActive(false);
    }

    private void BuildDoor(TMP_FontAsset font)
    {
        door = new GameObject("Sync Door");
        door.transform.SetParent(transform, false);
        door.transform.localPosition = DialOffset;
        Transform root = door.transform;

        // 深色門板，跟牆上線索的底板一樣用很暗的拉絲金屬貼圖，白字和刻度比較清楚。區域座標的原點是刻度盤圓心。
        Renderer panel = CreateBlock("Door Panel", root, new Vector3(0f, 0.22f, 0.03f), Quaternion.identity,
            new Vector3(0.96f, 0.74f, 0.02f), PanelColor);
        Texture2D metal = RuntimeGeometryMaterial.Texture("board_metal");
        if (metal != null)
            RuntimeGeometryMaterial.Paint(panel, new MaterialPropertyBlock(), Color.white, metal);

        ticks = new Transform[Steps + 1];
        tickRenderers = new Renderer[Steps + 1];
        labels = new TextMeshPro[Steps + 1];
        for (int step = 0; step <= Steps; step++)
        {
            Vector3 direction = StepDirection(step);
            // 刻度線的長邊（區域 Y）沿著半徑方向。
            Renderer tick = CreateBlock($"Tick {step}", root, direction * TickRadius + new Vector3(0f, 0f, 0.012f),
                Quaternion.Euler(0f, 0f, StepAngle(step) - 90f), TickSize, TickColor);
            ticks[step] = tick.transform;
            tickRenderers[step] = tick;
            labels[step] = CreateLabel($"Label {step}", root, direction * LabelRadius + new Vector3(0f, 0f, 0.005f), font);
        }

        title = CreateLabel("Knob Target", root, new Vector3(0f, 0.5f, 0.005f), font);

        // 指針繞圓心轉。needlePivot 的區域 Y 指向目前的刻度，指針本體往 Y 延伸。
        needlePivot = new GameObject("Needle Pivot").transform;
        needlePivot.SetParent(root, false);
        needlePivot.localPosition = new Vector3(0f, 0f, -0.01f);
        CreateBlock("Needle", needlePivot, new Vector3(0f, NeedleLength / 2f, 0f), Quaternion.identity,
            new Vector3(0.014f, NeedleLength, 0.008f), NeedleColor);
        CreateBlock("Hub", root, new Vector3(0f, 0f, -0.018f), Quaternion.identity,
            new Vector3(0.045f, 0.045f, 0.012f), HubColor);
        needlePivot.gameObject.SetActive(false);
    }

    private void LateUpdate()
    {
        if (server == null)
            return;

        bool visible = server.Stage == "SYNC";
        if (door.activeSelf != visible)
            door.SetActive(visible);
        if (!visible)
        {
            needleShown = false;
            return;
        }

        // 密室是在場景載入後才掛上的，所以每次顯示時才決定刻度盤放平台前面還是牆上。
        door.transform.localPosition = EscapeRoom.IsActive ? WallDialOffset : DialOffset;

        // PotTarget 是 1～8，還沒收到 CFG,SYNC 時是 null（ServerCountdown 會用 HELLO 補抓）。
        int target = server.PotTarget ?? 0;
        if (target != shownTarget)
            ShowTarget(target);

        UpdateNeedle();
    }

    private void ShowTarget(int target)
    {
        shownTarget = target;
        for (int step = 0; step <= Steps; step++)
        {
            bool isTarget = target > 0 && step == target;
            ticks[step].localScale = isTarget ? TargetTickSize : TickSize;
            Paint(tickRenderers[step], isTarget ? TargetColor : TickColor);
            labels[step].color = isTarget ? TargetColor : Color.white;
            SetLabel(labels[step], step.ToString(), isTarget ? TargetLabelHeight : LabelHeight, 0.1f);
        }

        string value = target > 0
            ? $"<color=#{ColorUtility.ToHtmlStringRGB(TargetColor)}>{target}</color>"
            : "--";
        SetLabel(title, "KNOB TARGET " + value, 0.075f, 0.85f);
    }

    private void UpdateNeedle()
    {
        // 還沒收到 POT（剛進 SYNC、或實體那邊還沒送）時先不畫指針，避免停在 0 被當成真的位置。
        bool hasPot = server.PotPosition.HasValue;
        if (needlePivot.gameObject.activeSelf != hasPot)
            needlePivot.gameObject.SetActive(hasPot);
        if (!hasPot)
        {
            needleShown = false;
            return;
        }

        float value = server.PotPosition.Value;
        // 第一次收到時直接跳過去，之後每幀往最新值靠近一部分。
        needleValue = needleShown
            ? Mathf.Lerp(needleValue, value, 1f - Mathf.Exp(-NeedleSmoothing * Time.unscaledDeltaTime))
            : value;
        needleShown = true;
        // 0～100 換成 0～9 刻度：value × 9 / 100（PROTOCOL 4.6）。
        needlePivot.localRotation = Quaternion.Euler(0f, 0f, StepAngle(needleValue * Steps / 100f) - 90f);
    }

    // 刻度 step 在圓上的角度：從右邊（+X）逆時針量，0 在 180°（左）、9 在 0°（右）。
    private static float StepAngle(float step)
    {
        return 180f - step * DegreesPerStep;
    }

    private static Vector3 StepDirection(float step)
    {
        float radians = StepAngle(step) * Mathf.Deg2Rad;
        return new Vector3(Mathf.Cos(radians), Mathf.Sin(radians), 0f);
    }

    private Renderer CreateBlock(string blockName, Transform parent, Vector3 localPosition, Quaternion localRotation,
        Vector3 size, Color color)
    {
        GameObject block = GameObject.CreatePrimitive(PrimitiveType.Cube);
        block.name = blockName;
        block.transform.SetParent(parent, false);
        block.transform.localPosition = localPosition;
        block.transform.localRotation = localRotation;
        block.transform.localScale = size;
        // 只用來顯示。關掉碰撞，才不會擋到控制器選取拉桿的射線。
        block.GetComponent<BoxCollider>().enabled = false;
        Renderer renderer = block.GetComponent<Renderer>();
        // 刻度、指針、門板都不吃光（Unlit）：場景調暗、霧和燈光改變時，亮度和對比都跟現在一樣。
        renderer.sharedMaterial = RuntimeGeometryMaterial.Unlit;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
        Paint(renderer, color);
        return renderer;
    }

    private void Paint(Renderer target, Color color)
    {
        // 所有方塊共用同一份材質，只用 MaterialPropertyBlock 改各自的底色。
        RuntimeGeometryMaterial.Paint(target, paint, color);
    }

    private static TextMeshPro CreateLabel(string labelName, Transform parent, Vector3 localPosition, TMP_FontAsset font)
    {
        var label = new GameObject(labelName, typeof(RectTransform), typeof(TextMeshPro));
        label.transform.SetParent(parent, false);
        label.transform.localPosition = localPosition;
        TextMeshPro text = label.GetComponent<TextMeshPro>();
        text.font = font;
        text.alignment = TextAlignmentOptions.Center;
        text.textWrappingMode = TextWrappingModes.NoWrap;
        text.color = Color.white;
        return text;
    }

    private static void SetLabel(TextMeshPro label, string message, float height, float maxWidth)
    {
        // 依字串量出需要的大小，再縮放到指定的世界高度，太寬時改用寬度限制。
        label.text = message;
        Vector2 size = label.GetPreferredValues(message);
        label.rectTransform.sizeDelta = size;
        if (size.x > 0f && size.y > 0f)
            label.transform.localScale = Vector3.one * Mathf.Min(height / size.y, maxWidth / size.x);
    }
}
