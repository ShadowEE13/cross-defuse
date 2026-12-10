using System.Collections.Generic;
using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 密室版（feature/vr-escape-room）：執行時在 MapRoot 底下建出房間 1（地圖房）、雷射地板、出口和房間 2。
// 進入 Main 場景會自動掛上，不用改場景；場景的 Lighting（#60 的天空、霧、光）照舊。
// 出口組（門、門框、EXIT 燈箱、同步鎖控制台、房間 2）每局依 MAP 移到出口格（E）那一欄，最上面那面牆跟著重排。
// 門在 DEFUSE 時往上滑開（開門音效在 GameFeedback），回到 IDLE 關上；協定和階段都沒改。
// 逃脫成功（OVER 而且 WIN）：房間 2 後牆、拔線表後面那段牆往旁邊滑開，外面是亮著暖白光的走廊，玩家可以走出去。
// 座標都是世界座標（MapRoot 在原點）：X 左右、Y 上下、Z 往地圖深處；地圖第 0 列在 Z = 14.6、第 7 列在 Z = 2。
// 素材：Resources/Textures（unity/tools/generate_textures.py）、Resources/CrossDefuseLaserGlow.shader。
[RequireComponent(typeof(MapGrid))]
public sealed class EscapeRoom : MonoBehaviour
{
    // 房間 1 內側的邊界。最上面那面牆（FarZ）剛好在第 0 列格子的外緣，平台停在出口格時離牆 0.9 m。
    // 待機時玩家站在 Z = 0，背後的牆離他 1.2 m。
    internal const float HalfWidth = 7.5f;
    internal const float BackZ = -1.2f;
    internal const float FarZ = 15.5f;
    internal const float Height = 4.5f;
    // 牆往下延伸到深淵底（#60 的深淵底在 Y = -12）。
    private const float PitDepth = 12.2f;
    private const float WallThickness = 0.3f;
    // 平台頂面的高度（平台中心 Y 0.1、厚 0.2）。門檻和房間 2 的地板都在這個高度。
    internal const float FloorY = 0.2f;
    internal const float DoorWidth = 1.2f;
    internal const float DoorHeight = 2.3f;
    // 牆面貼圖一張代表 2 × 2 m。
    private const float WallTextureMeters = 2f;
    // 門滑開／關上要幾秒。
    private const float DoorSeconds = 1.6f;

    // 同步鎖控制台：在門旁邊（比較靠房間中間的那一側）從牆上凸出來，拉桿裝在上面，刻度盤貼在上方的牆上。
    // 拉桿支點離出口那一欄 1.25 m、離牆 0.32 m、高 1.05 m；平台停在出口格時，站到平台前側角落伸手搆得到。
    private const float ConsoleOffsetX = 1.25f;
    private const float LeverPivotY = 1.05f;
    private const float LeverPivotFromWall = 0.32f;

    // 房間 2：門後面的小房間，內部寬 3.6、深 3.4、高 3.0 m，地板跟平台頂面同高，用搖桿走進去。
    internal const float Room2HalfWidth = 1.8f;
    internal const float Room2Depth = 3.4f;
    internal const float Room2Height = 3.0f;
    internal static float Room2BackZ => FarZ + WallThickness + Room2Depth;

    // 房間 2 後牆：左邊是拔線表，右邊是關著出口拉桿的籠子（都相對出口那一欄）。
    private const float WireBoardOffsetX = -0.75f;
    private const float WireBoardY = 1.75f;
    private const float CageOffsetX = 1.0f;
    private const float CageHalfWidth = 0.32f;
    private const float CageDepth = 0.6f;
    private const float CageTopY = 1.7f;
    // 籠門往上升開要幾秒。
    private const float GateSeconds = 0.8f;

    // 逃脫出口：房間 2 後牆相對出口那一欄 -1.45～0.15 m、高 2.4 m 的一段（就是拔線表後面），
    // WIN 時 1.5 秒往右滑進牆裡。外面是一段長 4 m、寬 2.2 m 的走廊，牆面全是不吃光的暖白色，看起來像透進來的光。
    private const float EscapeLeft = -1.45f;
    private const float EscapeRight = 0.15f;
    private const float EscapeHeight = 2.4f;
    private const float EscapeSeconds = 1.5f;
    private const float CorridorMargin = 0.3f;
    private const float CorridorLength = 4f;
    private const float CorridorHeight = 2.8f;
    // 外面的暖白光，跟房間裡的冷色燈條做對比。
    private static readonly Color DaylightColor = new Color(1f, 0.92f, 0.76f);

    // 雷射地板：格線（每 1.8 m）亮、格內每 0.45 m 一條暗的細線。只是畫面，沒有碰撞；往下是深淵。
    private const float LaserY = 0f;
    private const float LaserSpacing = MapGrid.CellSpacing / 4f;
    private const float BorderWidth = 0.07f;
    private const float FineWidth = 0.04f;
    private const float FineStrength = 0.45f;
    private const float LaserPulseSeconds = 2.4f;
    private static readonly Color LaserColor = new Color(1f, 0.12f, 0.08f);

    private static readonly Color WallTint = Color.white;
    private static readonly Color CeilingTint = new Color(0.55f, 0.55f, 0.6f);
    private static readonly Color EmitterColor = new Color(0.08f, 0.08f, 0.09f);
    private static readonly Color StripColor = new Color(0.55f, 0.85f, 1f);
    private static readonly Color CeilingLightColor = new Color(0.42f, 0.47f, 0.52f);
    private static readonly Color BeaconDim = new Color(0.35f, 0.02f, 0.01f);
    private static readonly Color BeaconBright = new Color(1f, 0.12f, 0.06f);
    private const float BeaconPulseSeconds = 1.2f;
    private static readonly Color ExitGreen = new Color(0.3f, 1f, 0.45f);
    private static readonly Color SignYellow = new Color(1f, 0.82f, 0.2f);
    private static readonly Color SignBack = new Color(0.02f, 0.02f, 0.025f);
    private static readonly Color ConsoleTint = new Color(0.7f, 0.72f, 0.78f);
    private static readonly Color CageColor = new Color(0.45f, 0.47f, 0.5f);
    private static readonly Color LockedRed = new Color(1f, 0.15f, 0.08f);

    private static EscapeRoom active;
    private static Mesh cubeMesh;

    private MapGrid mapGrid;
    private ServerCountdown server;
    private TMP_FontAsset font;
    private Transform root;

    private Renderer lasers;
    private Material laserMaterial;
    private readonly List<Renderer> beacons = new List<Renderer>();
    private MaterialPropertyBlock beaconPaint;

    // 最上面那面牆依出口位置重排的四段。
    private Transform farWallLeft;
    private Transform farWallRight;
    private Transform farWallBelowDoor;
    private Transform lintel;
    // 出口組：整組移到出口那一欄（區域座標的 X = 0 就是那一欄的中心）。
    private Transform exitGroup;
    private Transform door;
    private Transform console;
    private float placedExitX = float.NaN;
    // 0 = 門關著，1 = 全開。
    private float doorOpen;
    // 房間 2 的籠子：籠門、狀態燈、狀態文字。gateOpen 0 = 鎖著，1 = 全開。
    private Transform cageGate;
    private Renderer cageLamp;
    private TextMeshPro cageLabel;
    private MaterialPropertyBlock lampPaint;
    private float gateOpen;
    private string cageState;
    // 逃脫出口：滑門、外面的走廊和光（逃脫時才顯示）、光的材質。escapeOpen 0 = 關著，1 = 全開。
    private Transform escapeDoor;
    private GameObject escapeArea;
    private Material daylightMaterial;
    private float escapeOpen;

    // 有沒有密室（其他腳本用來決定要不要配合牆面調整位置）。
    internal static bool IsActive => active != null;

    // 目前出口那一欄的 X。待機時沒有地圖，門放在中間（X = 0）。
    internal float ExitX { get; private set; }
    // 控制台在門的哪一側：+1 右、-1 左，朝房間中間。
    private float ConsoleSide => ExitX > 0.01f ? -1f : 1f;

    // 同步鎖拉桿（VrSyncLever）的支點位置。回傳 false 時拉桿照原本的方式擺在平台前面。
    internal static bool TryGetLeverPivot(string stage, out Vector3 pivot)
    {
        pivot = Vector3.zero;
        if (active == null)
            return false;

        // SYNC：房間 1 門旁牆上的控制台。DEFUSE 起：房間 2 的籠子裡（DEFUSE 鎖著看得到、UNLOCK 籠門打開才拉得到）。
        if (stage == "SYNC")
        {
            pivot = active.ConsolePivot;
            return true;
        }
        if (stage == "DEFUSE" || stage == "UNLOCK" || stage == "FINAL")
        {
            pivot = active.CagePivot;
            return true;
        }
        return false;
    }

    // 拔線表（PuzzleClues 的 WireClue）在房間 2 後牆的位置，文字面向門口。
    internal static bool TryGetWireBoardPosition(out Vector3 position)
    {
        position = Vector3.zero;
        if (active == null)
            return false;
        position = new Vector3(active.ExitX + WireBoardOffsetX, WireBoardY, Room2BackZ - 0.06f);
        return true;
    }

    private Vector3 ConsolePivot => new Vector3(ExitX + ConsoleSide * ConsoleOffsetX, LeverPivotY, FarZ - LeverPivotFromWall);
    private Vector3 CagePivot => new Vector3(ExitX + CageOffsetX, LeverPivotY, Room2BackZ - LeverPivotFromWall);

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    private static void Install()
    {
        var map = FindFirstObjectByType<MapGrid>();
        if (map != null && map.GetComponent<EscapeRoom>() == null)
            map.gameObject.AddComponent<EscapeRoom>();
    }

    // 從 origin 沿 direction 看出去，離最近的牆（天花板、地板、門）有多遠，最多回傳 maxDistance。
    // 頭盔面板、倒數、結果牌用它避開牆：太近就拉到牆前面。沒有密室時直接回傳 maxDistance。
    internal static float ClearDistance(Vector3 origin, Vector3 direction, float maxDistance)
    {
        if (active == null || direction.sqrMagnitude < 1e-6f)
            return maxDistance;
        return Mathf.Min(maxDistance, active.Clear(origin, direction.normalized));
    }

    private void Awake()
    {
        active = this;
        mapGrid = GetComponent<MapGrid>();
        server = FindFirstObjectByType<ServerCountdown>();
        TextMeshPro countdown = server != null ? server.GetComponent<TextMeshPro>() : null;
        if (countdown != null)
            font = countdown.font;
        beaconPaint = new MaterialPropertyBlock();
        lampPaint = new MaterialPropertyBlock();

        root = new GameObject("Escape Room").transform;
        root.SetParent(transform, false);
        BuildShell();
        BuildLaserFloor();
        BuildExit();
        PlaceExit(0f);
    }

    private void OnDestroy()
    {
        if (active == this)
            active = null;
        if (laserMaterial != null)
            Destroy(laserMaterial);
        if (daylightMaterial != null)
            Destroy(daylightMaterial);
    }

    private void Update()
    {
        // 開局收到 MAP 後，出口移到 E 那一欄；待機（沒有地圖）時回到中間。
        bool mapVisible = mapGrid.TryGetCellCenter('E', out Vector3 exitCenter);
        float exitX = mapVisible ? exitCenter.x : 0f;
        if (!Mathf.Approximately(exitX, placedExitX))
            PlaceExit(exitX);

        // 雷射只在遊戲中出現。待機時有測試地板（Plane，Y = 0），雷射會跟它重疊。
        if (lasers != null)
        {
            if (lasers.enabled != mapVisible)
                lasers.enabled = mapVisible;
            if (mapVisible && laserMaterial != null)
            {
                float wave = 0.5f + 0.5f * Mathf.Sin(Time.unscaledTime * (2f * Mathf.PI / LaserPulseSeconds));
                laserMaterial.SetColor("_BaseColor", LaserColor * Mathf.Lerp(0.8f, 1.05f, wave));
            }
        }

        UpdateDoor();
        UpdateCage();
        UpdateEscape();

        float beat = 0.5f + 0.5f * Mathf.Sin(Time.unscaledTime * (2f * Mathf.PI / BeaconPulseSeconds));
        beaconPaint.SetColor("_BaseColor", Color.Lerp(BeaconDim, BeaconBright, beat * beat));
        foreach (Renderer beacon in beacons)
            beacon.SetPropertyBlock(beaconPaint);
    }

    // ---------- 房間 1 的外殼 ----------

    private void BuildShell()
    {
        float length = FarZ - BackZ;
        float wallHeight = Height + PitDepth;
        float wallCenterY = (Height - PitDepth) / 2f;
        float centerZ = (BackZ + FarZ) / 2f;
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");

        // 左右兩面牆和背後的牆（最上面那面牆依出口位置另外排）。都有碰撞，玩家走不出房間。
        CreateWall("Wall Left", new Vector3(-HalfWidth - WallThickness / 2f, wallCenterY, centerZ),
            new Vector3(WallThickness, wallHeight, length + 2f * WallThickness), panel, length, wallHeight);
        CreateWall("Wall Right", new Vector3(HalfWidth + WallThickness / 2f, wallCenterY, centerZ),
            new Vector3(WallThickness, wallHeight, length + 2f * WallThickness), panel, length, wallHeight);
        CreateWall("Wall Back", new Vector3(0f, wallCenterY, BackZ - WallThickness / 2f),
            new Vector3(2f * HalfWidth + 2f * WallThickness, wallHeight, WallThickness), panel, 2f * HalfWidth, wallHeight);
        Renderer ceiling = CreateWall("Ceiling", new Vector3(0f, Height + 0.1f, centerZ),
            new Vector3(2f * HalfWidth + 2f * WallThickness, 0.2f, length + 2f * WallThickness), panel, 2f * HalfWidth, length);
        PaintTiled(ceiling, CeilingTint, panel, new Vector2(2f * HalfWidth, length) / WallTextureMeters);

        // 天花板一排排的燈板（不吃光的淡白色），讓房間看起來有頂燈。
        var lights = new List<(Vector3, Vector3)>();
        for (int column = -1; column <= 1; column++)
        {
            for (int row = 0; row < 4; row++)
            {
                float z = BackZ + length * (row + 0.5f) / 4f;
                lights.Add((new Vector3(column * 4.5f, Height - 0.01f, z), new Vector3(2.2f, 0.02f, 0.5f)));
            }
        }
        CombineBoxes("Ceiling Lights", lights, RuntimeGeometryMaterial.Unlit, CeilingLightColor);

        // 牆上方一圈冷色燈條、四個角落的直燈條（不吃光）。
        float stripY = Height - 0.8f;
        var strips = new List<(Vector3, Vector3)>
        {
            (new Vector3(-HalfWidth + 0.02f, stripY, centerZ), new Vector3(0.04f, 0.05f, length)),
            (new Vector3(HalfWidth - 0.02f, stripY, centerZ), new Vector3(0.04f, 0.05f, length)),
            (new Vector3(0f, stripY, BackZ + 0.02f), new Vector3(2f * HalfWidth, 0.05f, 0.04f)),
            (new Vector3(0f, stripY, FarZ - 0.02f), new Vector3(2f * HalfWidth, 0.05f, 0.04f)),
        };
        foreach (float x in new[] { -HalfWidth + 0.03f, HalfWidth - 0.03f })
        {
            foreach (float z in new[] { BackZ + 0.03f, FarZ - 0.03f })
                strips.Add((new Vector3(x, Height / 2f, z), new Vector3(0.05f, Height, 0.05f)));
        }
        CombineBoxes("Light Strips", strips, RuntimeGeometryMaterial.Unlit, StripColor);

        // 四個上角的紅色警示燈，慢慢閃。
        foreach (float x in new[] { -HalfWidth + 0.12f, HalfWidth - 0.12f })
        {
            foreach (float z in new[] { BackZ + 0.12f, FarZ - 0.12f })
            {
                Renderer beacon = CreateBox("Warning Beacon", new Vector3(x, Height - 0.35f, z),
                    new Vector3(0.16f, 0.16f, 0.16f), RuntimeGeometryMaterial.Unlit, BeaconDim, null, Vector2.one, false);
                beacons.Add(beacon);
            }
        }

        // 側牆的警告牌、背牆的房號。文字面向房間裡面。
        CreateSign("Danger Sign Left", new Vector3(-HalfWidth + 0.06f, 2.5f, 7.5f), Quaternion.Euler(0f, -90f, 0f),
            "DANGER\n<size=60%>LASER FLOOR\nSTAY ON THE PLATFORM</size>");
        CreateSign("Danger Sign Right", new Vector3(HalfWidth - 0.06f, 2.5f, 7.5f), Quaternion.Euler(0f, 90f, 0f),
            "DANGER\n<size=60%>LASER FLOOR\nSTAY ON THE PLATFORM</size>");
        CreateSign("Room Sign", new Vector3(0f, 2.6f, BackZ + 0.06f), Quaternion.Euler(0f, 180f, 0f),
            "ROOM 01\n<size=60%>BOMB VAULT</size>");
    }

    private void CreateSign(string signName, Vector3 position, Quaternion rotation, string text)
    {
        // 黃黑斜紋外框＋黑底＋黃字。外框吃光，黑底和字不吃光，暗的房間裡也看得清楚。
        var sign = new GameObject(signName).transform;
        sign.SetParent(root, false);
        sign.SetPositionAndRotation(position, rotation);
        Renderer frame = CreatePart("Frame", sign, new Vector3(0f, 0f, 0.03f), new Vector3(2.1f, 0.95f, 0.04f),
            RuntimeGeometryMaterial.Shared, Color.white, RuntimeGeometryMaterial.Texture("hazard_stripes"), new Vector2(4f, 2f));
        frame.name = "Frame";
        CreatePart("Back", sign, new Vector3(0f, 0f, 0.005f), new Vector3(1.9f, 0.75f, 0.02f),
            RuntimeGeometryMaterial.Unlit, SignBack, null, Vector2.one);
        TextMeshPro label = CreateLabel("Text", sign, new Vector3(0f, 0f, -0.01f), new Vector2(1.85f, 0.72f), 2.6f, SignYellow);
        label.text = text;
        label.fontStyle = FontStyles.Bold;
    }

    // ---------- 雷射地板 ----------

    private void BuildLaserFloor()
    {
        var vertices = new List<Vector3>();
        var uvs = new List<Vector2>();
        var colors = new List<Color>();
        var triangles = new List<int>();
        float mapNearZ = MapGrid.CellLocalPosition(0, MapGrid.Size - 1, 0f).z - MapGrid.CellSpacing / 2f;
        float mapLeftX = MapGrid.CellLocalPosition(0, 0, 0f).x - MapGrid.CellSpacing / 2f;
        var border = new Color(1f, 1f, 1f, 1f);
        var fine = new Color(1f, 1f, 1f, FineStrength);

        // 橫的雷射（沿 X）：從背牆前一路排到最上面那面牆前。格線對齊第 7 列的外緣（Z = 1.1）。
        int first = Mathf.CeilToInt((BackZ + 0.05f - mapNearZ) / LaserSpacing);
        for (int n = first; mapNearZ + n * LaserSpacing < FarZ - 0.05f; n++)
        {
            float z = mapNearZ + n * LaserSpacing;
            bool isBorder = n >= 0 && n % 4 == 0;
            AddBeam(vertices, uvs, colors, triangles, new Vector3(-HalfWidth, LaserY, z), new Vector3(HalfWidth, LaserY, z),
                isBorder ? BorderWidth : FineWidth, isBorder ? border : fine);
        }

        // 直的雷射（沿 Z）：地圖左右邊界之間。
        for (int n = 0; n <= MapGrid.Size * 4; n++)
        {
            float x = mapLeftX + n * LaserSpacing;
            bool isBorder = n % 4 == 0;
            AddBeam(vertices, uvs, colors, triangles, new Vector3(x, LaserY, BackZ), new Vector3(x, LaserY, FarZ),
                isBorder ? BorderWidth : FineWidth, isBorder ? border : fine);
        }

        var mesh = new Mesh { name = "Laser Floor" };
        mesh.SetVertices(vertices);
        mesh.SetUVs(0, uvs);
        mesh.SetColors(colors);
        mesh.SetTriangles(triangles, 0);
        mesh.RecalculateBounds();

        var laserObject = new GameObject("Laser Floor", typeof(MeshFilter), typeof(MeshRenderer));
        laserObject.transform.SetParent(root, false);
        laserObject.GetComponent<MeshFilter>().sharedMesh = mesh;
        lasers = laserObject.GetComponent<MeshRenderer>();
        lasers.shadowCastingMode = ShadowCastingMode.Off;
        lasers.receiveShadows = false;

        Shader shader = Resources.Load<Shader>("CrossDefuseLaserGlow");
        Texture2D glow = RuntimeGeometryMaterial.Texture("laser_glow");
        if (shader != null && shader.isSupported && glow != null)
        {
            glow.wrapModeV = TextureWrapMode.Clamp;
            laserMaterial = new Material(shader) { name = "Laser Glow (runtime)" };
            laserMaterial.SetTexture("_BaseMap", glow);
            laserMaterial.SetColor("_BaseColor", LaserColor);
            lasers.sharedMaterial = laserMaterial;
        }
        else
        {
            // 讀不到發光 shader 時退回不吃光的紅色細條，至少看得到格線。
            Debug.LogWarning("CrossDefuseLaserGlow shader or laser_glow texture is missing; using plain lines.", this);
            lasers.sharedMaterial = RuntimeGeometryMaterial.Unlit;
            RuntimeGeometryMaterial.Paint(lasers, new MaterialPropertyBlock(), LaserColor);
        }
        lasers.enabled = false;

        // 牆腳的雷射發射器：每條雷射兩端各一個小黑盒。
        var emitters = new List<(Vector3, Vector3)>();
        for (int n = first; mapNearZ + n * LaserSpacing < FarZ - 0.05f; n++)
        {
            float z = mapNearZ + n * LaserSpacing;
            emitters.Add((new Vector3(-HalfWidth + 0.03f, LaserY, z), new Vector3(0.06f, 0.1f, 0.1f)));
            emitters.Add((new Vector3(HalfWidth - 0.03f, LaserY, z), new Vector3(0.06f, 0.1f, 0.1f)));
        }
        for (int n = 0; n <= MapGrid.Size * 4; n++)
        {
            float x = mapLeftX + n * LaserSpacing;
            emitters.Add((new Vector3(x, LaserY, BackZ + 0.03f), new Vector3(0.1f, 0.1f, 0.06f)));
            emitters.Add((new Vector3(x, LaserY, FarZ - 0.03f), new Vector3(0.1f, 0.1f, 0.06f)));
        }
        CombineBoxes("Laser Emitters", emitters, RuntimeGeometryMaterial.Shared, EmitterColor);
    }

    // 一條雷射＝兩片交叉的長條（一片水平、一片直立），從上面和側面看都是一道光。UV 的 V 是光束寬度方向。
    private static void AddBeam(List<Vector3> vertices, List<Vector2> uvs, List<Color> colors, List<int> triangles,
        Vector3 from, Vector3 to, float width, Color color)
    {
        Vector3 along = (to - from).normalized;
        Vector3 side = Vector3.Cross(Vector3.up, along).normalized * (width / 2f);
        Vector3 up = Vector3.up * (width / 2f);
        AddQuad(vertices, uvs, colors, triangles, from - side, from + side, to + side, to - side, color);
        AddQuad(vertices, uvs, colors, triangles, from - up, from + up, to + up, to - up, color);
    }

    private static void AddQuad(List<Vector3> vertices, List<Vector2> uvs, List<Color> colors, List<int> triangles,
        Vector3 a, Vector3 b, Vector3 c, Vector3 d, Color color)
    {
        int start = vertices.Count;
        vertices.Add(a);
        vertices.Add(b);
        vertices.Add(c);
        vertices.Add(d);
        uvs.Add(new Vector2(0f, 0f));
        uvs.Add(new Vector2(0f, 1f));
        uvs.Add(new Vector2(1f, 1f));
        uvs.Add(new Vector2(1f, 0f));
        for (int i = 0; i < 4; i++)
            colors.Add(color);
        triangles.Add(start);
        triangles.Add(start + 1);
        triangles.Add(start + 2);
        triangles.Add(start);
        triangles.Add(start + 2);
        triangles.Add(start + 3);
    }

    // ---------- 出口（最上面那面牆、門、EXIT 燈箱、同步鎖控制台、房間 2） ----------

    private void BuildExit()
    {
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");
        farWallLeft = CreateWall("Far Wall Left", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        farWallRight = CreateWall("Far Wall Right", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        farWallBelowDoor = CreateWall("Far Wall Below Door", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        lintel = CreateWall("Door Lintel", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;

        exitGroup = new GameObject("Exit Group").transform;
        exitGroup.SetParent(root, false);
        float wallZ = FarZ + WallThickness / 2f;

        // 門板嵌在牆的厚度裡，滑開時往上收進門楣。有碰撞：關著時走不過去。
        door = CreatePart("Exit Door", exitGroup, new Vector3(0f, FloorY + DoorHeight / 2f, wallZ),
            new Vector3(DoorWidth + 0.1f, DoorHeight, 0.08f), RuntimeGeometryMaterial.Shared, Color.white,
            RuntimeGeometryMaterial.Texture("door_panel"), Vector2.one, true).transform;

        // 門框：兩側和上方的黃黑斜紋，稍微凸出牆面。
        Texture2D hazard = RuntimeGeometryMaterial.Texture("hazard_stripes");
        float postHeight = DoorHeight + 0.14f;
        float frameZ = FarZ - 0.03f;
        CreatePart("Door Post Left", exitGroup, new Vector3(-DoorWidth / 2f - 0.07f, FloorY + postHeight / 2f, frameZ),
            new Vector3(0.14f, postHeight, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(1f, 8f));
        CreatePart("Door Post Right", exitGroup, new Vector3(DoorWidth / 2f + 0.07f, FloorY + postHeight / 2f, frameZ),
            new Vector3(0.14f, postHeight, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(1f, 8f));
        CreatePart("Door Header", exitGroup, new Vector3(0f, FloorY + DoorHeight + 0.07f, frameZ),
            new Vector3(DoorWidth + 0.28f, 0.14f, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(5f, 1f));

        // 門上方的綠色 EXIT 燈箱（不吃光）。
        var exitSign = new GameObject("Exit Sign").transform;
        exitSign.SetParent(exitGroup, false);
        exitSign.localPosition = new Vector3(0f, FloorY + DoorHeight + 0.45f, FarZ - 0.06f);
        CreatePart("Box", exitSign, new Vector3(0f, 0f, 0.04f), new Vector3(1.0f, 0.36f, 0.1f),
            RuntimeGeometryMaterial.Unlit, SignBack, null, Vector2.one);
        CreatePart("Glow Bar", exitSign, new Vector3(0f, -0.2f, 0f), new Vector3(1.0f, 0.025f, 0.03f),
            RuntimeGeometryMaterial.Unlit, ExitGreen, null, Vector2.one);
        TextMeshPro label = CreateLabel("Text", exitSign, new Vector3(0f, 0f, -0.015f), new Vector2(0.96f, 0.34f), 2.6f, ExitGreen);
        label.text = "EXIT";
        label.fontStyle = FontStyles.Bold;

        BuildConsole();
        BuildRoom2();
    }

    // 同步鎖控制台：從牆上凸出來的箱子，頂面在拉桿底座下面；底下一塊斜撐。
    // 拉桿本身（SyncLock、LeverBase）是場景裡原本那支，VrSyncLever 依 TryGetLeverPivot 搬過來。
    // 控制台浮在平台頂面上方 0.25 m 以上，平台沿第 0 列經過時不會撞到平台本體；沒有碰撞。
    private void BuildConsole()
    {
        console = new GameObject("Sync Console").transform;
        console.SetParent(exitGroup, false);
        BuildLeverMount(console, FarZ);
    }

    // 拉桿底下那個從牆上凸出來的箱子＋斜撐＋警示條。wallZ 是牆面的 Z，箱子往 -Z 凸出 0.5 m。
    private void BuildLeverMount(Transform parent, float wallZ)
    {
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");
        float top = LeverPivotY - 0.155f;
        CreatePart("Box", parent, new Vector3(0f, top - 0.2f, wallZ - 0.25f), new Vector3(0.55f, 0.4f, 0.5f),
            RuntimeGeometryMaterial.Shared, ConsoleTint, panel, new Vector2(0.3f, 0.2f));
        CreatePart("Brace", parent, new Vector3(0f, top - 0.55f, wallZ - 0.12f), new Vector3(0.3f, 0.3f, 0.24f),
            RuntimeGeometryMaterial.Shared, ConsoleTint * 0.7f, panel, new Vector2(0.15f, 0.15f));
        CreatePart("Trim", parent, new Vector3(0f, top - 0.02f, wallZ - 0.505f), new Vector3(0.55f, 0.04f, 0.02f),
            RuntimeGeometryMaterial.Shared, Color.white, RuntimeGeometryMaterial.Texture("hazard_stripes"), new Vector2(3f, 0.25f));
    }

    // 房間 2 後牆的籠子：拉桿底座＋四根柱子、頂板、兩側欄杆（不動），前面的籠門（UNLOCK 時往上升開），
    // 上方一顆狀態燈和一行字（鎖著紅色 LOCKED、打開綠色 PULL TO EXIT）。拉桿是場景裡那一支，VrSyncLever 搬進來。
    private void BuildCage(Transform room)
    {
        var cage = new GameObject("Exit Lever Cage").transform;
        cage.SetParent(room, false);
        cage.localPosition = new Vector3(CageOffsetX, 0f, 0f);
        float wallZ = Room2BackZ;
        BuildLeverMount(cage, wallZ);

        float bottom = LeverPivotY - 0.155f;
        float height = CageTopY - bottom;
        float frontZ = wallZ - CageDepth;
        float middleY = (bottom + CageTopY) / 2f;
        var frame = new List<(Vector3, Vector3)>();
        foreach (float x in new[] { -CageHalfWidth, CageHalfWidth })
        {
            foreach (float z in new[] { frontZ, wallZ - 0.02f })
                frame.Add((new Vector3(x, middleY, z), new Vector3(0.03f, height, 0.03f)));
            for (int i = 1; i < 5; i++)
                frame.Add((new Vector3(x, middleY, frontZ + CageDepth * i / 5f), new Vector3(0.015f, height, 0.015f)));
        }
        frame.Add((new Vector3(0f, CageTopY, wallZ - CageDepth / 2f), new Vector3(2f * CageHalfWidth + 0.03f, 0.03f, CageDepth)));
        CombineBoxes("Cage Frame", frame, RuntimeGeometryMaterial.Shared, CageColor, cage);

        // 籠門的原點在籠子正面底部，往上升 height 就整個離開開口。
        var gate = new List<(Vector3, Vector3)>();
        for (int i = 0; i < 8; i++)
        {
            float x = -CageHalfWidth + 2f * CageHalfWidth * (i + 0.5f) / 8f;
            gate.Add((new Vector3(x, height / 2f, 0f), new Vector3(0.015f, height, 0.015f)));
        }
        gate.Add((new Vector3(0f, 0.015f, 0f), new Vector3(2f * CageHalfWidth, 0.03f, 0.03f)));
        gate.Add((new Vector3(0f, height - 0.03f, 0f), new Vector3(2f * CageHalfWidth, 0.03f, 0.03f)));
        cageGate = CombineBoxes("Cage Gate", gate, RuntimeGeometryMaterial.Shared, CageColor, cage).transform;
        cageGate.localPosition = new Vector3(0f, bottom, frontZ - 0.02f);

        cageLamp = CreatePart("Status Lamp", cage, new Vector3(0f, CageTopY + 0.2f, wallZ - 0.07f), new Vector3(0.14f, 0.14f, 0.12f),
            RuntimeGeometryMaterial.Unlit, LockedRed, null, Vector2.one);
        CreatePart("Label Back", cage, new Vector3(0f, CageTopY + 0.48f, wallZ - 0.02f), new Vector3(0.9f, 0.24f, 0.03f),
            RuntimeGeometryMaterial.Unlit, SignBack, null, Vector2.one);
        cageLabel = CreateLabel("Status Text", cage, new Vector3(0f, CageTopY + 0.48f, wallZ - 0.04f), new Vector2(0.86f, 0.22f), 1.6f, LockedRed);
        cageLabel.fontStyle = FontStyles.Bold;
        cageLabel.text = "LOCKED";
    }

    // 房間 2 的外殼：門檻、地板、三面牆、天花板、燈。地板和牆有碰撞，玩家走得進去、走不出去。
    // 前牆就是房間 1 最上面那面牆（PlaceExit 會讓它夠寬）。
    private void BuildRoom2()
    {
        var room = new GameObject("Room 2").transform;
        room.SetParent(exitGroup, false);
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");
        float innerFront = FarZ + WallThickness;
        float backZ = Room2BackZ;
        float depth = backZ - innerFront;
        float centerZ = (innerFront + backZ) / 2f;
        float wallHeight = Room2Height + 0.5f;
        float wallCenterY = FloorY + Room2Height / 2f - 0.25f;

        // 門檻：門洞裡那一段地板，前緣離平台前緣 0.5 cm。
        float sillFront = FarZ - 0.07f;
        CreatePart("Sill", room, new Vector3(0f, FloorY / 2f, (sillFront + innerFront) / 2f),
            new Vector3(DoorWidth, FloorY, innerFront - sillFront), RuntimeGeometryMaterial.Shared, Color.white,
            RuntimeGeometryMaterial.Texture("platform_plate"), new Vector2(1f, 0.3f), true);
        CreatePart("Floor", room, new Vector3(0f, FloorY / 2f, centerZ),
            new Vector3(2f * Room2HalfWidth, FloorY, depth), RuntimeGeometryMaterial.Shared, Color.white,
            RuntimeGeometryMaterial.Texture("tile_plate"), new Vector2(2f, 2f), true);
        CreatePart("Wall Left", room, new Vector3(-Room2HalfWidth - WallThickness / 2f, wallCenterY, centerZ),
            new Vector3(WallThickness, wallHeight, depth + WallThickness), RuntimeGeometryMaterial.Shared, WallTint,
            panel, new Vector2(depth, wallHeight) / WallTextureMeters, true);
        CreatePart("Wall Right", room, new Vector3(Room2HalfWidth + WallThickness / 2f, wallCenterY, centerZ),
            new Vector3(WallThickness, wallHeight, depth + WallThickness), RuntimeGeometryMaterial.Shared, WallTint,
            panel, new Vector2(depth, wallHeight) / WallTextureMeters, true);
        BuildBackWall(room, wallCenterY - wallHeight / 2f, wallCenterY + wallHeight / 2f);
        // 天花板從最上面那面牆的中間蓋到後牆外緣，不會凸出到房間 1。
        float ceilingFront = FarZ + WallThickness / 2f;
        float ceilingBack = backZ + WallThickness;
        CreatePart("Ceiling", room, new Vector3(0f, FloorY + Room2Height + 0.1f, (ceilingFront + ceilingBack) / 2f),
            new Vector3(2f * Room2HalfWidth + 2f * WallThickness, 0.2f, ceilingBack - ceilingFront), RuntimeGeometryMaterial.Shared,
            CeilingTint, panel, new Vector2(2f * Room2HalfWidth, depth) / WallTextureMeters, true);
        CreatePart("Ceiling Light", room, new Vector3(0f, FloorY + Room2Height - 0.01f, centerZ),
            new Vector3(1.6f, 0.02f, 0.6f), RuntimeGeometryMaterial.Unlit, CeilingLightColor, null, Vector2.one);
        CreatePart("Light Strip Left", room, new Vector3(-Room2HalfWidth + 0.02f, FloorY + Room2Height - 0.4f, centerZ),
            new Vector3(0.04f, 0.05f, depth), RuntimeGeometryMaterial.Unlit, StripColor, null, Vector2.one);
        CreatePart("Light Strip Right", room, new Vector3(Room2HalfWidth - 0.02f, FloorY + Room2Height - 0.4f, centerZ),
            new Vector3(0.04f, 0.05f, depth), RuntimeGeometryMaterial.Unlit, StripColor, null, Vector2.one);

        var sign = new GameObject("Room 2 Sign").transform;
        sign.SetParent(room, false);
        sign.localPosition = new Vector3(-Room2HalfWidth + 0.06f, FloorY + 2.1f, centerZ);
        sign.localRotation = Quaternion.Euler(0f, -90f, 0f);
        CreatePart("Back", sign, new Vector3(0f, 0f, 0.01f), new Vector3(1.3f, 0.5f, 0.02f),
            RuntimeGeometryMaterial.Unlit, SignBack, null, Vector2.one);
        TextMeshPro label = CreateLabel("Text", sign, new Vector3(0f, 0f, -0.005f), new Vector2(1.2f, 0.45f), 2.2f, StripColor);
        label.text = "ROOM 02\n<size=60%>CONTROL</size>";
        label.fontStyle = FontStyles.Bold;

        BuildCage(room);
        BuildEscape(room);
    }

    // 房間 2 的後牆分成四段，中間留逃脫出口；出口平常由一片跟牆一樣的滑門擋住（拔線表就掛在它前面）。
    private void BuildBackWall(Transform room, float bottom, float top)
    {
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");
        float z = Room2BackZ + WallThickness / 2f;
        float outerLeft = -Room2HalfWidth - WallThickness;
        float outerRight = Room2HalfWidth + WallThickness;
        float openingTop = FloorY + EscapeHeight;
        AddWallPiece("Wall Back Left", room, outerLeft, EscapeLeft, bottom, top, z, panel);
        AddWallPiece("Wall Back Right", room, EscapeRight, outerRight, bottom, top, z, panel);
        AddWallPiece("Wall Back Lintel", room, EscapeLeft, EscapeRight, openingTop, top, z, panel);
        // 出口下方的牆頂比地板低 1 cm，跟走廊的地板不會重疊閃爍。
        AddWallPiece("Wall Back Below", room, EscapeLeft, EscapeRight, bottom, FloorY - 0.01f, z, panel);

        // 滑門嵌在牆的厚度裡，左右各多 5 cm 藏進牆；打開時往右滑進右邊那段牆。
        float width = EscapeRight - EscapeLeft + 0.1f;
        escapeDoor = CreatePart("Escape Door", room, new Vector3((EscapeLeft + EscapeRight) / 2f, FloorY + EscapeHeight / 2f, z),
            new Vector3(width, EscapeHeight, 0.08f), RuntimeGeometryMaterial.Shared, WallTint * 0.85f, panel,
            new Vector2(width, EscapeHeight) / WallTextureMeters, true).transform;
    }

    private void AddWallPiece(string pieceName, Transform room, float left, float right, float bottom, float top, float z,
        Texture2D panel)
    {
        var size = new Vector3(right - left, top - bottom, WallThickness);
        CreatePart(pieceName, room, new Vector3((left + right) / 2f, (bottom + top) / 2f, z), size, RuntimeGeometryMaterial.Shared,
            WallTint, panel, new Vector2(size.x, size.y) / WallTextureMeters, true);
    }

    // 逃脫出口外面：暖白色的走廊（地板、兩側、天花板、盡頭都有碰撞），加上照進房間 2 的光：
    // 出口平面上的一層光幕、斜照進來的三道光、地上的一片光。光都用雷射地板的加法 shader，顏色換成暖白。
    private void BuildEscape(Transform room)
    {
        escapeArea = new GameObject("Escape Daylight").gameObject;
        escapeArea.transform.SetParent(room, false);
        Transform area = escapeArea.transform;
        float backZ = Room2BackZ;
        float start = backZ + WallThickness;
        float end = start + CorridorLength;
        float left = EscapeLeft - CorridorMargin;
        float right = EscapeRight + CorridorMargin;
        float middleX = (left + right) / 2f;
        float middleZ = (start + end) / 2f;
        float ceiling = FloorY + CorridorHeight;

        CreatePart("Floor", area, new Vector3(middleX, FloorY / 2f, (backZ + end) / 2f), new Vector3(right - left, FloorY, end - backZ),
            RuntimeGeometryMaterial.Unlit, DaylightColor * 0.82f, null, Vector2.one, true);
        CreatePart("Wall Left", area, new Vector3(left - 0.1f, (FloorY + ceiling) / 2f, middleZ), new Vector3(0.2f, CorridorHeight, CorridorLength),
            RuntimeGeometryMaterial.Unlit, DaylightColor * 0.95f, null, Vector2.one, true);
        CreatePart("Wall Right", area, new Vector3(right + 0.1f, (FloorY + ceiling) / 2f, middleZ), new Vector3(0.2f, CorridorHeight, CorridorLength),
            RuntimeGeometryMaterial.Unlit, DaylightColor * 0.95f, null, Vector2.one, true);
        CreatePart("Ceiling", area, new Vector3(middleX, ceiling + 0.1f, middleZ), new Vector3(right - left + 0.4f, 0.2f, CorridorLength),
            RuntimeGeometryMaterial.Unlit, DaylightColor, null, Vector2.one, true);
        CreatePart("End", area, new Vector3(middleX, (FloorY + ceiling) / 2f, end + 0.1f), new Vector3(right - left + 0.4f, CorridorHeight, 0.2f),
            RuntimeGeometryMaterial.Unlit, Color.Lerp(DaylightColor, Color.white, 0.6f), null, Vector2.one, true);

        Shader shader = Resources.Load<Shader>("CrossDefuseLaserGlow");
        if (shader != null && shader.isSupported)
        {
            daylightMaterial = new Material(shader) { name = "Daylight Glow (runtime)" };
            daylightMaterial.SetTexture("_BaseMap", Texture2D.whiteTexture);
            daylightMaterial.SetColor("_BaseColor", Color.black);
            BuildDaylightGlow(area, backZ);
        }
        escapeArea.SetActive(false);
    }

    private void BuildDaylightGlow(Transform area, float backZ)
    {
        var vertices = new List<Vector3>();
        var uvs = new List<Vector2>();
        var colors = new List<Color>();
        var triangles = new List<int>();
        float middleX = (EscapeLeft + EscapeRight) / 2f;
        float halfWidth = (EscapeRight - EscapeLeft) / 2f;
        float wallFace = backZ - 0.02f;

        // 光幕：貼著出口、整片淡淡的光，左右兩邊柔和地淡掉。
        AddSoftQuad(vertices, uvs, colors, triangles,
            new Vector3(middleX - halfWidth, FloorY, wallFace), new Vector3(middleX + halfWidth, FloorY, wallFace),
            new Vector3(middleX - halfWidth, FloorY + EscapeHeight, wallFace), new Vector3(middleX + halfWidth, FloorY + EscapeHeight, wallFace),
            0.35f, 0.35f);
        // 地上的一片光：從出口往房間裡 2.4 m，越遠越淡、越寬（不超出房間 2 的牆）。
        float farZ = backZ - 2.4f;
        float farLeft = Mathf.Max(-Room2HalfWidth + 0.02f, middleX - halfWidth - 0.4f);
        float farRight = Mathf.Min(Room2HalfWidth - 0.02f, middleX + halfWidth + 0.4f);
        AddSoftQuad(vertices, uvs, colors, triangles,
            new Vector3(farLeft, FloorY + 0.004f, farZ), new Vector3(farRight, FloorY + 0.004f, farZ),
            new Vector3(middleX - halfWidth, FloorY + 0.004f, wallFace), new Vector3(middleX + halfWidth, FloorY + 0.004f, wallFace),
            0f, 0.8f);
        // 三道從出口上緣斜照到地上的光。
        for (int i = -1; i <= 1; i++)
        {
            float x = middleX + i * halfWidth * 0.6f;
            AddSoftQuad(vertices, uvs, colors, triangles,
                new Vector3(x - 0.2f, FloorY + 0.05f, backZ - 2f), new Vector3(x + 0.2f, FloorY + 0.05f, backZ - 2f),
                new Vector3(x - 0.12f, FloorY + EscapeHeight - 0.1f, wallFace), new Vector3(x + 0.12f, FloorY + EscapeHeight - 0.1f, wallFace),
                0f, 0.25f);
        }

        var mesh = new Mesh { name = "Daylight Glow" };
        mesh.SetVertices(vertices);
        mesh.SetUVs(0, uvs);
        mesh.SetColors(colors);
        mesh.SetTriangles(triangles, 0);
        mesh.RecalculateBounds();
        var glow = new GameObject("Daylight Glow", typeof(MeshFilter), typeof(MeshRenderer));
        glow.transform.SetParent(area, false);
        glow.GetComponent<MeshFilter>().sharedMesh = mesh;
        var renderer = glow.GetComponent<MeshRenderer>();
        renderer.sharedMaterial = daylightMaterial;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
    }

    // 一片左右兩邊柔和淡出的四邊形：中間兩條縱向帶子亮、最外側透明。
    // bottomStrength、topStrength 是下緣（a、b）和上緣（c、d）的亮度，存在頂點顏色的 alpha。
    private static void AddSoftQuad(List<Vector3> vertices, List<Vector2> uvs, List<Color> colors, List<int> triangles,
        Vector3 bottomLeft, Vector3 bottomRight, Vector3 topLeft, Vector3 topRight, float bottomStrength, float topStrength)
    {
        float[] across = { 0f, 0.25f, 0.75f, 1f };
        float[] edge = { 0f, 1f, 1f, 0f };
        int start = vertices.Count;
        for (int i = 0; i < across.Length; i++)
        {
            vertices.Add(Vector3.Lerp(bottomLeft, bottomRight, across[i]));
            vertices.Add(Vector3.Lerp(topLeft, topRight, across[i]));
            uvs.Add(new Vector2(across[i], 0f));
            uvs.Add(new Vector2(across[i], 1f));
            colors.Add(new Color(1f, 1f, 1f, bottomStrength * edge[i]));
            colors.Add(new Color(1f, 1f, 1f, topStrength * edge[i]));
        }
        for (int i = 0; i < across.Length - 1; i++)
        {
            int a = start + 2 * i;
            triangles.Add(a);
            triangles.Add(a + 1);
            triangles.Add(a + 3);
            triangles.Add(a);
            triangles.Add(a + 3);
            triangles.Add(a + 2);
        }
    }

    // 依出口那一欄的 X 重排最上面那面牆（門的左右兩段、門楣、門下方），並把出口組移過去。
    private void PlaceExit(float exitX)
    {
        placedExitX = exitX;
        ExitX = exitX;
        float wallZ = FarZ + WallThickness / 2f;
        float doorLeft = exitX - DoorWidth / 2f;
        float doorRight = exitX + DoorWidth / 2f;
        // 出口在最邊邊那一欄時，房間 2 會超出房間 1 的寬度；最上面那面牆一起加寬，房間 2 的前牆才不會缺一角。
        float outerLeft = Mathf.Min(-HalfWidth, exitX - Room2HalfWidth) - WallThickness;
        float outerRight = Mathf.Max(HalfWidth, exitX + Room2HalfWidth) + WallThickness;
        float wallHeight = Height + PitDepth;
        float wallCenterY = (Height - PitDepth) / 2f;

        FitWall(farWallLeft, new Vector3((outerLeft + doorLeft) / 2f, wallCenterY, wallZ),
            new Vector3(doorLeft - outerLeft, wallHeight, WallThickness));
        FitWall(farWallRight, new Vector3((doorRight + outerRight) / 2f, wallCenterY, wallZ),
            new Vector3(outerRight - doorRight, wallHeight, WallThickness));
        // 門下方的牆頂比門檻低 1 cm，跟門檻的地板不會重疊閃爍。
        float belowTop = FloorY - 0.01f;
        FitWall(farWallBelowDoor, new Vector3(exitX, (belowTop - PitDepth) / 2f, wallZ),
            new Vector3(DoorWidth, belowTop + PitDepth, WallThickness));
        float lintelBottom = FloorY + DoorHeight;
        FitWall(lintel, new Vector3(exitX, (lintelBottom + Height) / 2f, wallZ),
            new Vector3(DoorWidth, Height - lintelBottom, WallThickness));

        exitGroup.localPosition = new Vector3(exitX, 0f, 0f);
        console.localPosition = new Vector3(ConsoleSide * ConsoleOffsetX, 0f, 0f);
    }

    // 逃脫成功（OVER 而且 WIN）時打開；其他時候（含 Reset 回到 IDLE、新的一局）關上、光收掉。斷線重連時照目前狀態追上。
    private void UpdateEscape()
    {
        bool escaped = server != null && server.Stage == "OVER" && server.RoundWon && server.RoundEndReason != null;
        float target = escaped ? 1f : 0f;
        if (Mathf.Approximately(escapeOpen, target))
            return;

        escapeOpen = Mathf.MoveTowards(escapeOpen, target, Time.unscaledDeltaTime / EscapeSeconds);
        float eased = Mathf.SmoothStep(0f, 1f, escapeOpen);
        Vector3 doorPosition = escapeDoor.localPosition;
        doorPosition.x = (EscapeLeft + EscapeRight) / 2f + eased * (EscapeRight - EscapeLeft + 0.1f);
        escapeDoor.localPosition = doorPosition;

        bool showDaylight = escapeOpen > 0f;
        if (escapeArea.activeSelf != showDaylight)
            escapeArea.SetActive(showDaylight);
        if (daylightMaterial != null)
            daylightMaterial.SetColor("_BaseColor", DaylightColor * eased);
    }

    // UNLOCK、FINAL 時籠門打開、燈變綠；OVER 維持原狀；其他時候鎖著。解鎖音效在 GameFeedback（DEFUSE→UNLOCK）。
    private void UpdateCage()
    {
        string stage = server != null ? server.Stage : null;
        bool open = stage == "UNLOCK" || stage == "FINAL";
        bool keep = stage == "OVER" && gateOpen > 0.5f;
        float target = open || keep ? 1f : 0f;
        if (!Mathf.Approximately(gateOpen, target))
        {
            gateOpen = Mathf.MoveTowards(gateOpen, target, Time.unscaledDeltaTime / GateSeconds);
            float height = CageTopY - (LeverPivotY - 0.155f);
            Vector3 gatePosition = cageGate.localPosition;
            gatePosition.y = LeverPivotY - 0.155f + Mathf.SmoothStep(0f, 1f, gateOpen) * height;
            cageGate.localPosition = gatePosition;
        }

        string state = stage == "FINAL" || (stage == "UNLOCK" && server.IsUnlockLeverPulled) ? "LEVER PULLED"
            : open || keep ? "PULL TO EXIT" : "LOCKED";
        if (state == cageState)
            return;

        cageState = state;
        Color color = state == "LOCKED" ? LockedRed : ExitGreen;
        cageLabel.text = state;
        cageLabel.color = color;
        lampPaint.SetColor("_BaseColor", color);
        cageLamp.SetPropertyBlock(lampPaint);
    }

    // DEFUSE、UNLOCK、FINAL 時門開著；OVER 維持原狀；其他（IDLE、EXPLORE、SYNC）關上。斷線重連時照目前階段直接追上。
    private void UpdateDoor()
    {
        string stage = server != null ? server.Stage : null;
        bool open = stage == "DEFUSE" || stage == "UNLOCK" || stage == "FINAL";
        float target = open || (stage == "OVER" && doorOpen > 0.5f) ? 1f : 0f;
        if (Mathf.Approximately(doorOpen, target))
            return;

        doorOpen = Mathf.MoveTowards(doorOpen, target, Time.unscaledDeltaTime / DoorSeconds);
        float lift = Mathf.SmoothStep(0f, 1f, doorOpen) * (DoorHeight + 0.05f);
        door.localPosition = new Vector3(0f, FloorY + DoorHeight / 2f + lift, FarZ + WallThickness / 2f);
    }

    private void FitWall(Transform wall, Vector3 center, Vector3 size)
    {
        wall.position = center;
        wall.localScale = size;
        // 貼圖依牆面大小重複，牆變長時板子不會被拉寬。
        PaintTiled(wall.GetComponent<Renderer>(), WallTint, RuntimeGeometryMaterial.Texture("wall_panel"),
            new Vector2(Mathf.Max(size.x, size.z), size.y) / WallTextureMeters);
    }

    // ---------- 避開牆的距離 ----------

    // 三個空間：1 = 房間 1（往下算到深淵底）、2 = 房間 2（門洞那段牆的厚度也算進來）、3 = 逃脫出口外的走廊。
    // 射線先算離開目前空間的距離；如果剛好從打開的門洞或逃脫出口穿出去，就接著算下一個空間（最多三段）。
    // 最後再跟擋在路上的東西（房間 1 的控制台、房間 2 的籠子）比，取比較近的。
    private float Clear(Vector3 origin, Vector3 direction)
    {
        int space = SpaceAt(origin);
        if (space == 0)
            return float.PositiveInfinity;

        float distance = 0f;
        Vector3 point = origin;
        for (int hop = 0; hop < 3 && space != 0; hop++)
        {
            SpaceBounds(space, out Vector3 min, out Vector3 max);
            float step = ExitDistance(point, direction, min, max);
            distance += step;
            point += direction * step;
            space = NextSpace(space, point);
        }

        return Mathf.Min(distance, ObstacleDistance(origin, direction));
    }

    private int SpaceAt(Vector3 point)
    {
        for (int space = 1; space <= 3; space++)
        {
            if (space == 3 && escapeOpen <= 0f)
                break;
            SpaceBounds(space, out Vector3 min, out Vector3 max);
            if (Inside(point, min, max))
                return space;
        }
        return 0;
    }

    private void SpaceBounds(int space, out Vector3 min, out Vector3 max)
    {
        switch (space)
        {
            case 1:
                min = new Vector3(-HalfWidth, -PitDepth, BackZ);
                max = new Vector3(HalfWidth, Height, FarZ);
                break;
            case 2:
                min = new Vector3(ExitX - Room2HalfWidth, FloorY, FarZ);
                max = new Vector3(ExitX + Room2HalfWidth, FloorY + Room2Height, Room2BackZ);
                break;
            default:
                min = new Vector3(ExitX + EscapeLeft - CorridorMargin, FloorY, Room2BackZ);
                max = new Vector3(ExitX + EscapeRight + CorridorMargin, FloorY + CorridorHeight, Room2BackZ + WallThickness + CorridorLength);
                break;
        }
    }

    // point 在 space 的邊界上：從打開的門洞或逃脫出口出去，回傳下一個空間；碰到牆回傳 0。
    private int NextSpace(int space, Vector3 point)
    {
        bool onDoorPlane = Mathf.Abs(point.z - FarZ) < 0.01f;
        bool onEscapePlane = Mathf.Abs(point.z - Room2BackZ) < 0.01f;
        if (space == 1 && onDoorPlane && InDoorway(point))
            return 2;
        if (space == 2 && onDoorPlane && InDoorway(point))
            return 1;
        if (space == 2 && onEscapePlane && InEscape(point))
            return 3;
        if (space == 3 && onEscapePlane && InEscape(point))
            return 2;
        return 0;
    }

    private bool InDoorway(Vector3 point)
    {
        float openHeight = DoorHeight * Mathf.SmoothStep(0f, 1f, doorOpen);
        return Mathf.Abs(point.x - ExitX) < DoorWidth / 2f && point.y >= FloorY && point.y < FloorY + openHeight;
    }

    private bool InEscape(Vector3 point)
    {
        float openWidth = (EscapeRight - EscapeLeft) * Mathf.SmoothStep(0f, 1f, escapeOpen);
        float x = point.x - ExitX;
        return x > EscapeLeft && x < EscapeLeft + openWidth && point.y >= FloorY && point.y < FloorY + EscapeHeight;
    }

    // 擋在路上、比牆近的東西：房間 1 的同步鎖控制台（含拉桿）、房間 2 的籠子（含拉下的把手、上方的燈和字）。
    private float ObstacleDistance(Vector3 origin, Vector3 direction)
    {
        Vector3 console = ConsolePivot;
        float nearest = EntryDistance(origin, direction,
            new Vector3(console.x - 0.3f, LeverPivotY - 0.9f, FarZ - 0.52f),
            new Vector3(console.x + 0.3f, LeverPivotY + 0.45f, FarZ));
        float cageX = ExitX + CageOffsetX;
        nearest = Mathf.Min(nearest, EntryDistance(origin, direction,
            new Vector3(cageX - CageHalfWidth - 0.05f, LeverPivotY - 0.7f, Room2BackZ - CageDepth - 0.12f),
            new Vector3(cageX + CageHalfWidth + 0.05f, CageTopY + 0.62f, Room2BackZ)));
        return nearest;
    }

    // 從盒子外面射進盒子的距離（slab 法）；沒有打到、或起點就在盒子裡面時回傳無限遠（不擋）。
    private static float EntryDistance(Vector3 origin, Vector3 direction, Vector3 min, Vector3 max)
    {
        float near = 0f;
        float far = float.PositiveInfinity;
        for (int axis = 0; axis < 3; axis++)
        {
            if (Mathf.Abs(direction[axis]) < 1e-6f)
            {
                if (origin[axis] < min[axis] || origin[axis] > max[axis])
                    return float.PositiveInfinity;
                continue;
            }

            float t1 = (min[axis] - origin[axis]) / direction[axis];
            float t2 = (max[axis] - origin[axis]) / direction[axis];
            if (t1 > t2)
                (t1, t2) = (t2, t1);
            near = Mathf.Max(near, t1);
            far = Mathf.Min(far, t2);
            if (near > far)
                return float.PositiveInfinity;
        }
        return near > 0f ? near : float.PositiveInfinity;
    }

    private static bool Inside(Vector3 point, Vector3 min, Vector3 max)
    {
        return point.x >= min.x && point.x <= max.x && point.y >= min.y && point.y <= max.y &&
               point.z >= min.z && point.z <= max.z;
    }

    // 從盒子裡面往 direction 走，碰到盒子邊界的距離。
    private static float ExitDistance(Vector3 origin, Vector3 direction, Vector3 min, Vector3 max)
    {
        float distance = float.PositiveInfinity;
        for (int axis = 0; axis < 3; axis++)
        {
            if (direction[axis] > 1e-5f)
                distance = Mathf.Min(distance, (max[axis] - origin[axis]) / direction[axis]);
            else if (direction[axis] < -1e-5f)
                distance = Mathf.Min(distance, (min[axis] - origin[axis]) / direction[axis]);
        }
        return Mathf.Max(0f, distance);
    }

    // ---------- 建立物件的小工具 ----------

    private Renderer CreateWall(string wallName, Vector3 center, Vector3 size, Texture2D texture, float faceWidth, float faceHeight)
    {
        Renderer wall = CreateBox(wallName, center, size, RuntimeGeometryMaterial.Shared, WallTint, texture,
            new Vector2(faceWidth, faceHeight) / WallTextureMeters, true);
        return wall;
    }

    private Renderer CreateBox(string boxName, Vector3 center, Vector3 size, Material material, Color color,
        Texture2D texture, Vector2 tiling, bool solid)
    {
        GameObject box = GameObject.CreatePrimitive(PrimitiveType.Cube);
        box.name = boxName;
        box.transform.SetParent(root, false);
        box.transform.position = center;
        box.transform.localScale = size;
        if (!solid)
            Destroy(box.GetComponent<Collider>());
        Renderer renderer = box.GetComponent<Renderer>();
        renderer.sharedMaterial = material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        PaintTiled(renderer, color, texture, tiling);
        return renderer;
    }

    // 掛在 parent 底下、用區域座標擺的方塊。solid 是 false 時沒有碰撞。
    private Renderer CreatePart(string partName, Transform parent, Vector3 localPosition, Vector3 size, Material material,
        Color color, Texture2D texture, Vector2 tiling, bool solid = false)
    {
        GameObject box = GameObject.CreatePrimitive(PrimitiveType.Cube);
        box.name = partName;
        if (!solid)
            Destroy(box.GetComponent<Collider>());
        box.transform.SetParent(parent, false);
        box.transform.localPosition = localPosition;
        box.transform.localScale = size;
        Renderer renderer = box.GetComponent<Renderer>();
        renderer.sharedMaterial = material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        PaintTiled(renderer, color, texture, tiling);
        return renderer;
    }

    private TextMeshPro CreateLabel(string labelName, Transform parent, Vector3 localPosition, Vector2 size, float fontSize, Color color)
    {
        var item = new GameObject(labelName, typeof(RectTransform), typeof(TextMeshPro));
        item.transform.SetParent(parent, false);
        item.transform.localPosition = localPosition;
        var label = item.GetComponent<TextMeshPro>();
        if (font != null)
            label.font = font;
        label.rectTransform.sizeDelta = size;
        label.fontSize = fontSize;
        label.color = color;
        label.alignment = TextAlignmentOptions.Center;
        label.textWrappingMode = TextWrappingModes.NoWrap;
        // 字太長時自動縮小，不會超出牌子。
        label.enableAutoSizing = true;
        label.fontSizeMin = fontSize * 0.25f;
        label.fontSizeMax = fontSize;
        return label;
    }

    private static void PaintTiled(Renderer target, Color color, Texture2D texture, Vector2 tiling)
    {
        var block = new MaterialPropertyBlock();
        block.SetColor("_BaseColor", color);
        if (texture != null)
        {
            block.SetTexture("_BaseMap", texture);
            block.SetVector("_BaseMap_ST", new Vector4(tiling.x, tiling.y, 0f, 0f));
        }
        target.SetPropertyBlock(block);
    }

    // 很多個不會動的小方塊合成一個網格，只多一次繪製。
    // parent 是 null 時放在 root 底下、用世界座標；有 parent 時用 parent 的區域座標。
    private Renderer CombineBoxes(string meshName, List<(Vector3 center, Vector3 size)> boxes, Material material, Color color,
        Transform parent = null)
    {
        if (cubeMesh == null)
        {
            GameObject cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
            cubeMesh = cube.GetComponent<MeshFilter>().sharedMesh;
            Destroy(cube);
        }

        var parts = new CombineInstance[boxes.Count];
        for (int i = 0; i < boxes.Count; i++)
        {
            parts[i] = new CombineInstance
            {
                mesh = cubeMesh,
                transform = Matrix4x4.TRS(boxes[i].center, Quaternion.identity, boxes[i].size)
            };
        }

        var mesh = new Mesh { name = meshName };
        mesh.CombineMeshes(parts, true, true);
        var combined = new GameObject(meshName, typeof(MeshFilter), typeof(MeshRenderer));
        combined.transform.SetParent(parent != null ? parent : root, false);
        combined.GetComponent<MeshFilter>().sharedMesh = mesh;
        var renderer = combined.GetComponent<MeshRenderer>();
        renderer.sharedMaterial = material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        RuntimeGeometryMaterial.Paint(renderer, new MaterialPropertyBlock(), color);
        return renderer;
    }
}
