using TMPro;
using UnityEngine;

// 掛在 MapRoot。依 MAP 定位按鈕線索，並在平台抵達出口、進入拔線階段後顯示拔線表。
[RequireComponent(typeof(MapGrid))]
public sealed class PuzzleClues : MonoBehaviour
{
    // 文字放在格子中心前方的閱讀高度。平台要靠近那格才顯示。
    private static readonly Vector3 ClueOffset = new Vector3(0f, 1.35f, 1.15f);
    // 拔線表放在出口平台左前方，中央留給同步鎖拉桿。
    private static readonly Vector3 WireClueOffset = new Vector3(-0.5f, 1.55f, 1.65f);
    private const float ReadDistance = 0.5f;
    private static readonly Color PanelColor = new Color(0.025f, 0.04f, 0.065f);

    // CountdownText 上的 ServerCountdown 提供遊戲階段。
    [SerializeField] private ServerCountdown server;
    // Moving Platform 的 Transform，用來判斷玩家的平台有沒有到線索格。
    [SerializeField] private Transform platform;
    // ButtonClue 上的 3D TextMeshPro，文字內容由場景的 Inspector 設定。
    [SerializeField] private TextMeshPro buttonClue;
    // WireClue 上的 3D TextMeshPro，顯示序號末位和線色的對照表。
    [SerializeField] private TextMeshPro wireClue;

    private MapGrid mapGrid;
    // PrepareText 算好的按鈕線索大小。密室版貼到牆上時以它為準等比例縮小。
    private Vector3 buttonClueScale = Vector3.one;

    private void Awake()
    {
        mapGrid = GetComponent<MapGrid>();
        if (server == null || platform == null || buttonClue == null)
        {
            Debug.LogWarning("Assign Server, Platform and Button Clue on MapRoot.", this);
            enabled = false;
            return;
        }

        PrepareText(buttonClue);
        buttonClueScale = buttonClue.transform.localScale;
        if (wireClue != null)
            PrepareText(wireClue);
    }

    private static void PrepareText(TextMeshPro clue)
    {
        // 保留手動輸入的換行，量出文字需要的空間，再縮成世界座標中適合閱讀的大小。
        clue.textWrappingMode = TextWrappingModes.NoWrap;
        clue.alignment = TextAlignmentOptions.Center;
        clue.color = Color.white;
        Vector2 textSize = clue.GetPreferredValues(clue.text);
        clue.rectTransform.sizeDelta = textSize;
        if (textSize.x > 0f && textSize.y > 0f)
        {
            // 給兩張表更多寬高，讓字比原本的 1.1 × 0.55 公尺文字區更大。
            float scale = Mathf.Min(1.45f / textSize.x, 0.80f / textSize.y);
            clue.transform.localScale = Vector3.one * scale;
            AddBackground(clue.transform, textSize, scale);
        }

        clue.gameObject.SetActive(false);
    }

    private static void AddBackground(Transform textTransform, Vector2 textSize, float textScale)
    {
        // 底板是文字的子物件，和文字一起定位、顯示與隱藏。換算成區域座標後，
        // 底板在世界座標上仍保有固定的邊距與厚度。
        GameObject panel = GameObject.CreatePrimitive(PrimitiveType.Cube);
        panel.name = "Clue Background";
        panel.transform.SetParent(textTransform, false);
        float padding = 0.12f / textScale;
        float depth = 0.02f / textScale;
        panel.transform.localPosition = new Vector3(0f, 0f, depth);
        panel.transform.localScale = new Vector3(textSize.x + padding, textSize.y + padding, depth);
        panel.GetComponent<BoxCollider>().enabled = false;

        // 用深色底板和白字提高對比，白字不會直接疊在亮色的場景背景上。
        Renderer panelRenderer = panel.GetComponent<Renderer>();
        panelRenderer.shadowCastingMode = UnityEngine.Rendering.ShadowCastingMode.Off;
        panelRenderer.receiveShadows = false;
        // 底板不吃光（Unlit），用很暗的拉絲金屬貼圖，像釘在牆上的金屬牌；場景調暗時對比也不變。
        // 讀不到貼圖時維持原本的深色純色。
        panelRenderer.sharedMaterial = RuntimeGeometryMaterial.Unlit;
        Texture2D metal = RuntimeGeometryMaterial.Texture("board_metal");
        RuntimeGeometryMaterial.Paint(panelRenderer, new MaterialPropertyBlock(),
            metal != null ? Color.white : PanelColor, metal);
    }

    private void PlaceButtonClue(Vector3 cellCenter)
    {
        Vector3 position = cellCenter + ClueOffset;
        float fit = 1f;
        // 密室版：線索格在第 0 列時，牌子會跑到最上面那面牆後面。改貼在牆前，
        // 依離平台的距離等比例縮小，看起來跟原本差不多大。
        float wallLimit = EscapeRoom.FarZ - 0.08f;
        if (EscapeRoom.IsActive && position.z > wallLimit)
        {
            fit = Mathf.Clamp((wallLimit - cellCenter.z) / ClueOffset.z, 0.5f, 1f);
            position.z = wallLimit;
        }

        buttonClue.transform.SetPositionAndRotation(position, Quaternion.identity);
        buttonClue.transform.localScale = buttonClueScale * fit;
    }

    private void LateUpdate()
    {
        bool visible = false;
        if (server.Stage == "EXPLORE" && mapGrid.TryGetCellCenter('1', out Vector3 center))
        {
            // 只比較 X、Z，因為平台和地圖格子本來就有不同的高度。
            float x = platform.position.x - center.x;
            float z = platform.position.z - center.z;
            visible = x * x + z * z <= ReadDistance * ReadDistance;
            if (visible)
                PlaceButtonClue(center);
        }

        if (buttonClue.gameObject.activeSelf != visible)
            buttonClue.gameObject.SetActive(visible);

        if (wireClue == null)
            return;

        // 在 DEFUSE 時平台已經停在出口，所以用平台的位置定位拔線表。
        bool showWireClue = server.Stage == "DEFUSE";
        if (showWireClue)
        {
            // 密室版：拔線表掛在房間 2 的後牆（門滑開後走進去看）；沒有密室時照原本放在平台前方。
            Vector3 position = EscapeRoom.TryGetWireBoardPosition(out Vector3 board)
                ? board
                : platform.position + WireClueOffset;
            wireClue.transform.SetPositionAndRotation(position, Quaternion.identity);
        }
        if (wireClue.gameObject.activeSelf != showWireClue)
            wireClue.gameObject.SetActive(showWireClue);
    }
}
