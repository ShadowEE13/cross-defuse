using UnityEngine;
using UnityEngine.Rendering;

// 掛在 Main Camera 上。伺服器確認失誤增加時，短暫染紅視野邊緣。
[RequireComponent(typeof(Camera))]
public sealed class HitVignette : MonoBehaviour
{
    // CountdownText 上的 ServerCountdown 提供伺服器計算的失誤次數。
    [SerializeField] private ServerCountdown server;
    [SerializeField, Min(0.05f), Tooltip("紅色邊緣淡出所需的秒數。")]
    private float durationSeconds = 1f;
    [SerializeField, Range(0f, 1f), Tooltip("失誤出現當下的紅色邊緣強度。")]
    private float intensity = 0.9f;
    [SerializeField] private Color hitColor = new Color(1f, 0.08f, 0.04f);

    private static readonly int HitColorProperty = Shader.PropertyToID("_HitColor");
    private Camera playerCamera;
    private MeshRenderer overlayRenderer;
    private Mesh overlayMesh;
    private Material overlayMaterial;
    private bool hasStrikeCount;
    private int previousStrikeCount;
    private bool flashing;
    private float flashStartedAt;

    private void Awake()
    {
        playerCamera = GetComponent<Camera>();
        Shader shader = Resources.Load<Shader>("HitVignetteOverlay");
        if (shader == null)
        {
            Debug.LogError("HitVignetteOverlay shader is missing.", this);
            enabled = false;
            return;
        }

        // Quad 放在相機前方，Shader 再將它投到整張畫面，中心保持透明。
        var overlay = new GameObject("Hit Vignette Overlay", typeof(MeshFilter), typeof(MeshRenderer));
        overlay.layer = gameObject.layer;
        overlay.transform.SetParent(transform, false);
        overlay.transform.localPosition = Vector3.forward * (playerCamera.nearClipPlane + 0.2f);
        overlayMesh = new Mesh
        {
            name = "Hit Vignette Quad",
            vertices = new[]
            {
                new Vector3(-0.5f, -0.5f, 0f), new Vector3(-0.5f, 0.5f, 0f),
                new Vector3(0.5f, 0.5f, 0f), new Vector3(0.5f, -0.5f, 0f)
            },
            uv = new[] { Vector2.zero, Vector2.up, Vector2.one, Vector2.right },
            triangles = new[] { 0, 1, 2, 0, 2, 3 }
        };
        overlay.GetComponent<MeshFilter>().sharedMesh = overlayMesh;
        overlayMaterial = new Material(shader);
        overlayRenderer = overlay.GetComponent<MeshRenderer>();
        overlayRenderer.sharedMaterial = overlayMaterial;
        overlayRenderer.shadowCastingMode = ShadowCastingMode.Off;
        overlayRenderer.receiveShadows = false;
        overlayRenderer.enabled = false;
    }

    private void OnEnable()
    {
        RenderPipelineManager.beginCameraRendering += BeginCameraRendering;
        RenderPipelineManager.endCameraRendering += EndCameraRendering;
    }

    private void BeginCameraRendering(ScriptableRenderContext context, Camera camera)
    {
        // 只有玩家相機渲染時才顯示，避免紅框也蓋住編輯器的 Scene 視窗。
        if (overlayRenderer != null)
            overlayRenderer.enabled = camera == playerCamera && flashing;
    }

    private void EndCameraRendering(ScriptableRenderContext context, Camera camera)
    {
        if (camera == playerCamera && overlayRenderer != null)
            overlayRenderer.enabled = false;
    }

    private void LateUpdate()
    {
        if (server == null || !server.IsConnected)
        {
            hasStrikeCount = false;
            flashing = false;
            return;
        }

        int strikes = server.StrikeCount;
        // 啟動或重新連上時，先記下當下的數字。之後增加才視為這次收到的新失誤。
        if (server.Stage == "IDLE")
            flashing = false;
        else if (hasStrikeCount && strikes > previousStrikeCount && intensity > 0f)
        {
            flashing = true;
            flashStartedAt = Time.unscaledTime;
        }
        hasStrikeCount = true;
        previousStrikeCount = strikes;

        if (!flashing)
            return;

        float progress = (Time.unscaledTime - flashStartedAt) / durationSeconds;
        if (progress >= 1f)
        {
            flashing = false;
            return;
        }

        Color color = hitColor;
        color.a *= intensity * (1f - Mathf.SmoothStep(0f, 1f, progress));
        overlayMaterial.SetColor(HitColorProperty, color);
    }

    private void OnDisable()
    {
        RenderPipelineManager.beginCameraRendering -= BeginCameraRendering;
        RenderPipelineManager.endCameraRendering -= EndCameraRendering;
        if (overlayRenderer != null)
            overlayRenderer.enabled = false;
        flashing = false;
        hasStrikeCount = false;
    }

    private void OnDestroy()
    {
        if (overlayRenderer != null)
            Destroy(overlayRenderer.gameObject);
        if (overlayMesh != null)
            Destroy(overlayMesh);
        if (overlayMaterial != null)
            Destroy(overlayMaterial);
    }
}
