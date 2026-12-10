using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 掛在 CountdownText。收到勝負時在玩家前方放一張世界座標的結果牌。
[RequireComponent(typeof(ServerCountdown), typeof(TextMeshPro))]
public sealed class WorldRoundResult : MonoBehaviour
{
    [SerializeField, Min(0.5f), Tooltip("結果牌距離玩家相機的公尺數。")]
    private float viewDistance = 1.6f;
    // 結果牌偏離正前方超過這個角度（只看水平方向）就重新擺到玩家前面，轉頭或低頭時不會找不到。
    private const float RecenterAngle = 60f;

    private ServerCountdown server;
    private Camera playerCamera;
    private Transform panel;
    private TextMeshPro title;
    private TextMeshPro detail;

    private void Awake()
    {
        server = GetComponent<ServerCountdown>();
        playerCamera = GetComponentInParent<Camera>();
        TMP_FontAsset font = GetComponent<TextMeshPro>().font;

        // 面板是獨立的場景物件，定位後就留在原地，玩家轉頭時不會跟著轉。
        panel = new GameObject("Round Result Panel").transform;
        GameObject background = GameObject.CreatePrimitive(PrimitiveType.Cube);
        background.name = "Panel Background";
        background.transform.SetParent(panel, false);
        background.transform.localPosition = new Vector3(0f, 0f, 0.02f);
        background.transform.localScale = new Vector3(1.38f, 0.54f, 0.04f);
        background.GetComponent<BoxCollider>().enabled = false;
        Renderer renderer = background.GetComponent<Renderer>();
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
        renderer.sharedMaterial = RuntimeGeometryMaterial.Shared;
        var paint = new MaterialPropertyBlock();
        paint.SetColor("_BaseColor", new Color(0.025f, 0.04f, 0.065f));
        renderer.SetPropertyBlock(paint);

        title = CreateLabel("Result Title", 0.10f, font);
        title.fontStyle = FontStyles.Bold;
        detail = CreateLabel("Result Detail", -0.10f, font);
        panel.gameObject.SetActive(false);
    }

    private TextMeshPro CreateLabel(string labelName, float height, TMP_FontAsset font)
    {
        var label = new GameObject(labelName, typeof(RectTransform), typeof(TextMeshPro));
        label.transform.SetParent(panel, false);
        label.transform.localPosition = new Vector3(0f, height, -0.025f);
        TextMeshPro text = label.GetComponent<TextMeshPro>();
        text.font = font;
        text.alignment = TextAlignmentOptions.Center;
        text.textWrappingMode = TextWrappingModes.NoWrap;
        return text;
    }

    private void LateUpdate()
    {
        if (server.Stage != "OVER" || server.RoundEndReason == null)
        {
            if (panel.gameObject.activeSelf)
                panel.gameObject.SetActive(false);
            return;
        }

        if (playerCamera == null)
            playerCamera = Camera.main;
        if (playerCamera == null)
            return;

        if (panel.gameObject.activeSelf)
        {
            // 已經顯示：玩家轉身轉太遠，就把牌子移回正前方。
            Vector3 toPanel = Vector3.ProjectOnPlane(panel.position - playerCamera.transform.position, Vector3.up);
            if (Vector3.Angle(HorizontalForward(playerCamera.transform), toPanel) > RecenterAngle)
                PlaceInFront();
            return;
        }

        bool won = server.RoundWon;
        title.color = won ? new Color(0.38f, 0.95f, 0.7f) : new Color(1f, 0.46f, 0.4f);
        SetLabel(title, won ? "DEFUSED" : "ROUND FAILED", 1.14f, 0.16f);
        SetLabel(detail, server.RoundEndReason switch
        {
            "DEFUSED" => "All required modules solved",
            "TIME" => "Time ran out",
            "WIRE" => "Wrong wire pulled",
            "STRIKES" => "Too many strikes",
            _ => server.RoundEndReason
        }, 1.12f, 0.08f);

        PlaceInFront();
        panel.gameObject.SetActive(true);
    }

    // 擺在眼睛高度的正前方，牌子保持直立。只用水平方向，
    // 結束那一刻玩家正低頭看視野下緣的倒數，牌子也不會被擺到地板或平台裡。
    private void PlaceInFront()
    {
        Transform viewpoint = playerCamera.transform;
        Vector3 forward = HorizontalForward(viewpoint);
        // 密室版：面前的牆比 viewDistance 近時，牌子貼到牆前 10 cm，並等比例縮小，看起來一樣大。
        float clear = EscapeRoom.ClearDistance(viewpoint.position, forward, viewDistance + 0.1f) - 0.1f;
        float fraction = Mathf.Clamp(clear / viewDistance, 0.3f, 1f);
        panel.SetPositionAndRotation(viewpoint.position + forward * (viewDistance * fraction),
            Quaternion.LookRotation(forward, Vector3.up));
        panel.localScale = Vector3.one * fraction;
    }

    // 相機前方去掉上下的分量。幾乎正對地板或天空時改用相機的上方：低頭時它指向前方，抬頭時反過來取負號。
    private static Vector3 HorizontalForward(Transform viewpoint)
    {
        Vector3 forward = Vector3.ProjectOnPlane(viewpoint.forward, Vector3.up);
        if (forward.sqrMagnitude < 0.01f)
            forward = Vector3.ProjectOnPlane(viewpoint.forward.y < 0f ? viewpoint.up : -viewpoint.up, Vector3.up);
        return forward.normalized;
    }

    private static void SetLabel(TextMeshPro label, string message, float width, float height)
    {
        // 依字串長度縮放，保持整行在面板上，並留出標題和原因的閱讀空間。
        label.text = message;
        Vector2 size = label.GetPreferredValues(message);
        label.rectTransform.sizeDelta = size;
        if (size.x > 0f && size.y > 0f)
            label.transform.localScale = Vector3.one * Mathf.Min(width / size.x, height / size.y);
    }

    private void OnDisable()
    {
        if (panel != null)
            panel.gameObject.SetActive(false);
    }

    private void OnDestroy()
    {
        if (panel != null)
            Destroy(panel.gameObject);
    }
}
