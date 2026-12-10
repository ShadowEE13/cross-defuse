using System.Collections.Generic;
using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 密室版（feature/vr-escape-room）：執行時在 MapRoot 底下建出房間 1（地圖房）、雷射地板和出口。
// 進入 Main 場景會自動掛上，不用改場景；場景的 Lighting（#60 的天空、霧、光）照舊。
// 出口（門、門框、EXIT 燈箱）每局依 MAP 移到出口格（E）那一欄，最上面那面牆跟著重排。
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

    private static EscapeRoom active;
    private static Mesh cubeMesh;

    private MapGrid mapGrid;
    private TMP_FontAsset font;
    private Transform root;

    private Renderer lasers;
    private Material laserMaterial;
    private readonly List<Renderer> beacons = new List<Renderer>();
    private MaterialPropertyBlock beaconPaint;

    // 跟著出口那一欄移動的東西。
    private Transform farWallLeft;
    private Transform farWallRight;
    private Transform farWallBelowDoor;
    private Transform lintel;
    private Transform door;
    private Transform doorFrame;
    private Transform exitSign;
    private float placedExitX = float.NaN;

    // 有沒有密室（其他腳本用來決定要不要配合牆面調整位置）。
    internal static bool IsActive => active != null;

    // 目前出口那一欄的 X。待機時沒有地圖，門放在中間（X = 0）。
    internal float ExitX { get; private set; }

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
        var server = FindFirstObjectByType<ServerCountdown>();
        TextMeshPro countdown = server != null ? server.GetComponent<TextMeshPro>() : null;
        if (countdown != null)
            font = countdown.font;
        beaconPaint = new MaterialPropertyBlock();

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

    // ---------- 出口（最上面那面牆、門、EXIT 燈箱） ----------

    private void BuildExit()
    {
        Texture2D panel = RuntimeGeometryMaterial.Texture("wall_panel");
        farWallLeft = CreateWall("Far Wall Left", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        farWallRight = CreateWall("Far Wall Right", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        farWallBelowDoor = CreateWall("Far Wall Below Door", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;
        lintel = CreateWall("Door Lintel", Vector3.zero, Vector3.one, panel, 1f, 1f).transform;

        // 門板嵌在牆的厚度裡；之後滑開時往上收進門楣。
        Renderer doorRenderer = CreateBox("Exit Door", Vector3.zero, new Vector3(DoorWidth + 0.1f, DoorHeight, 0.08f),
            RuntimeGeometryMaterial.Shared, Color.white, RuntimeGeometryMaterial.Texture("door_panel"), Vector2.one, true);
        door = doorRenderer.transform;

        // 門框：兩側和上方的黃黑斜紋，稍微凸出牆面。
        doorFrame = new GameObject("Door Frame").transform;
        doorFrame.SetParent(root, false);
        Texture2D hazard = RuntimeGeometryMaterial.Texture("hazard_stripes");
        float postHeight = DoorHeight + 0.14f;
        CreatePart("Post Left", doorFrame, new Vector3(-DoorWidth / 2f - 0.07f, postHeight / 2f, -0.03f),
            new Vector3(0.14f, postHeight, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(1f, 8f));
        CreatePart("Post Right", doorFrame, new Vector3(DoorWidth / 2f + 0.07f, postHeight / 2f, -0.03f),
            new Vector3(0.14f, postHeight, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(1f, 8f));
        CreatePart("Header", doorFrame, new Vector3(0f, DoorHeight + 0.07f, -0.03f),
            new Vector3(DoorWidth + 0.28f, 0.14f, 0.06f), RuntimeGeometryMaterial.Shared, Color.white, hazard, new Vector2(5f, 1f));

        // 門上方的綠色 EXIT 燈箱（不吃光）。
        exitSign = new GameObject("Exit Sign").transform;
        exitSign.SetParent(root, false);
        CreatePart("Box", exitSign, new Vector3(0f, 0f, 0.04f), new Vector3(1.0f, 0.36f, 0.1f),
            RuntimeGeometryMaterial.Unlit, SignBack, null, Vector2.one);
        CreatePart("Glow Bar", exitSign, new Vector3(0f, -0.2f, 0.0f), new Vector3(1.0f, 0.025f, 0.03f),
            RuntimeGeometryMaterial.Unlit, ExitGreen, null, Vector2.one);
        TextMeshPro label = CreateLabel("Text", exitSign, new Vector3(0f, 0f, -0.015f), new Vector2(0.96f, 0.34f), 2.6f, ExitGreen);
        label.text = "EXIT";
        label.fontStyle = FontStyles.Bold;
    }

    // 依出口那一欄的 X 重排最上面那面牆：門的左右兩段、門楣、門下方，以及門、門框、EXIT 燈箱。
    private void PlaceExit(float exitX)
    {
        placedExitX = exitX;
        ExitX = exitX;
        float wallZ = FarZ + WallThickness / 2f;
        float doorLeft = exitX - DoorWidth / 2f;
        float doorRight = exitX + DoorWidth / 2f;
        float outerLeft = -HalfWidth - WallThickness;
        float outerRight = HalfWidth + WallThickness;
        float wallHeight = Height + PitDepth;
        float wallCenterY = (Height - PitDepth) / 2f;

        FitWall(farWallLeft, new Vector3((outerLeft + doorLeft) / 2f, wallCenterY, wallZ),
            new Vector3(doorLeft - outerLeft, wallHeight, WallThickness));
        FitWall(farWallRight, new Vector3((doorRight + outerRight) / 2f, wallCenterY, wallZ),
            new Vector3(outerRight - doorRight, wallHeight, WallThickness));
        // 門下方的牆頂比門檻低 1 cm，之後房間 2 的地板蓋在上面時不會跟它重疊閃爍。
        float belowTop = FloorY - 0.01f;
        FitWall(farWallBelowDoor, new Vector3(exitX, (belowTop - PitDepth) / 2f, wallZ),
            new Vector3(DoorWidth, belowTop + PitDepth, WallThickness));
        float lintelBottom = FloorY + DoorHeight;
        FitWall(lintel, new Vector3(exitX, (lintelBottom + Height) / 2f, wallZ),
            new Vector3(DoorWidth, Height - lintelBottom, WallThickness));

        door.position = new Vector3(exitX, FloorY + DoorHeight / 2f, wallZ);
        doorFrame.position = new Vector3(exitX, FloorY, FarZ);
        exitSign.position = new Vector3(exitX, FloorY + DoorHeight + 0.45f, FarZ - 0.06f);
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

    private float Clear(Vector3 origin, Vector3 direction)
    {
        // 在房間 1 裡：射線離開房間 1 內側的距離（往下算到深淵底）。
        var roomMin = new Vector3(-HalfWidth, -PitDepth, BackZ);
        var roomMax = new Vector3(HalfWidth, Height, FarZ);
        if (Inside(origin, roomMin, roomMax))
            return ExitDistance(origin, direction, roomMin, roomMax);
        return float.PositiveInfinity;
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

    // 掛在 parent 底下、用區域座標擺的小方塊（沒有碰撞）。
    private Renderer CreatePart(string partName, Transform parent, Vector3 localPosition, Vector3 size, Material material,
        Color color, Texture2D texture, Vector2 tiling)
    {
        GameObject box = GameObject.CreatePrimitive(PrimitiveType.Cube);
        box.name = partName;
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
    private void CombineBoxes(string meshName, List<(Vector3 center, Vector3 size)> boxes, Material material, Color color)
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
        combined.transform.SetParent(root, false);
        combined.GetComponent<MeshFilter>().sharedMesh = mesh;
        var renderer = combined.GetComponent<MeshRenderer>();
        renderer.sharedMaterial = material;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        RuntimeGeometryMaterial.Paint(renderer, new MaterialPropertyBlock(), color);
    }
}
