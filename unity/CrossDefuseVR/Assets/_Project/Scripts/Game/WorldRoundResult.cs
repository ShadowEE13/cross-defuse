using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 掛在 CountdownText。收到勝負時在玩家前方放一張世界座標的結果牌。
[RequireComponent(typeof(ServerCountdown), typeof(TextMeshPro))]
public sealed class WorldRoundResult : MonoBehaviour
{
    [SerializeField, Min(0.5f), Tooltip("結果牌距離玩家相機的公尺數。")]
    private float viewDistance = 1.6f;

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

        if (panel.gameObject.activeSelf)
            return;

        if (playerCamera == null)
            playerCamera = Camera.main;
        if (playerCamera == null)
            return;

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

        Transform viewpoint = playerCamera.transform;
        panel.SetPositionAndRotation(viewpoint.position + viewpoint.forward * viewDistance, viewpoint.rotation);
        panel.gameObject.SetActive(true);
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
