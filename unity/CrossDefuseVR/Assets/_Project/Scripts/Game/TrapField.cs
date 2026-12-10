using System.Collections.Generic;
using UnityEngine;

// 掛在 MapRoot 上。每一個 T 對應一顆尖刺球，位置由本局的 MAP 決定。
[RequireComponent(typeof(MapGrid))]
public sealed class TrapField : MonoBehaviour
{
    private enum MotionPattern
    {
        Mixed,
        Horizontal,
        Diagonal,
        Circle
    }

    [Header("Motion")]
    [SerializeField, Tooltip("Mixed 會讓不同尖刺球輪流使用橫移、斜移和繞圈。")]
    private MotionPattern pattern = MotionPattern.Mixed;
    [SerializeField, Min(0.1f), Tooltip("橫移或斜移一個來回、繞圓一圈所需的秒數。")]
    private float cycleSeconds = 3f;
    [SerializeField, Range(0f, 0.5f), Tooltip("球心離格子中心最遠的距離，占格距的比例。0.29 代表 29%。")]
    private float travelFraction = 0.5f;
    [SerializeField, Min(0f), Tooltip("球心離地的基準高度，單位為公尺。")]
    private float centerHeight = 1.15f;
    [SerializeField, Min(0f), Tooltip("球心上下浮動的幅度，單位為公尺。")]
    private float bobDistance = 0.6f;
    [SerializeField, Min(0f), Tooltip("球繞自身 Y 軸旋轉的速度，單位為度／秒。")]
    private float spinDegreesPerSecond = 80f;

    [Header("Visibility")]
    [SerializeField, Range(0, MapGrid.Size - 1), Tooltip("VR 玩家看得到幾格內的尖刺球：以平台所在格為中心，上下左右各幾格（2＝周圍 5×5）。只影響畫面，碰撞照舊。")]
    private int visibleRange = 2;
    [SerializeField, Min(0.01f), Tooltip("尖刺球進出視野時放大、縮小的秒數。")]
    private float fadeSeconds = 0.35f;

    [Header("Appearance")]
    [SerializeField, Range(0.05f, 0.4f), Tooltip("球身的半徑，單位為公尺。")]
    private float bodyRadius = 0.14f;
    [SerializeField, Range(0.01f, 0.3f), Tooltip("從尖刺底面到尖端的長度，單位為公尺。")]
    private float spikeLength = 0.105f;
    [SerializeField] private Color bodyColor = new Color(0.55f, 0.08f, 0.035f);
    [SerializeField] private Color spikeColor = new Color(1f, 0.55f, 0.16f);

    [Header("Hit Detection")]
    // 使用 XR Origin 上既有的膠囊範圍代表玩家，由伺服器統一計算失誤次數。
    [SerializeField] private CharacterController playerBody;
    [SerializeField] private ServerCountdown server;
    [SerializeField, Min(0f), Tooltip("受到陷阱或墜落傷害後，暫時不會再扣失誤的秒數。")]
    private float invulnerabilitySeconds = 2f;

    [Header("Fall Recovery")]
    // Moving Platform 上的載人元件，負責把掉下去的玩家放回平台中央。
    [SerializeField] private PlatformRider platformRider;
    // 待機用的 Plane。開局後隱藏，結束時恢復原本的啟用狀態。
    [SerializeField] private GameObject testFloor;
    [SerializeField, Min(0.1f), Tooltip("玩家腳下低於平台頂面多少公尺時，視為墜落。")]
    private float fallDistance = 0.75f;

    private static readonly Vector3 DiagonalDirection = new Vector3(1f, 0f, 1f).normalized;
    private static readonly Vector3[] SpikeDirections =
    {
        Vector3.up, Vector3.down, Vector3.left, Vector3.right, Vector3.forward, Vector3.back
    };

    // 每顆球保留原本那一格的中心位置和格子座標。晃動時從中心算偏移，避免累加後飄出格子。
    // shown 是目前顯示的程度（0 隱藏～1 完整），進出視野時用它放大縮小。
    private sealed class Trap
    {
        public Transform visual;
        public Vector3 center;
        public int x;
        public int y;
        public float shown;
    }

    private readonly List<Trap> traps = new();
    private Mesh spikeMesh;
    private float trapRadius;
    private float motionPhase;
    private float spinAngle;
    private float nextHitAt;
    private bool restoreTestFloor;

    public void ShowMap(string cells)
    {
        ClearMap();
        // 球身和尖刺在建立時決定尺寸。保存這批球的最大半徑，給擺幅限制用。
        trapRadius = Mathf.Max(bodyRadius, bodyRadius * 0.75f + spikeLength);
        for (int index = 0; index < cells.Length; index++)
        {
            if (cells[index] != 'T')
                continue;

            int x = index % MapGrid.Size;
            int y = index / MapGrid.Size;
            Vector3 center = MapGrid.CellLocalPosition(x, y, 0f);
            GameObject trap = CreateTrap(x, y);
            trap.transform.localPosition = center + Vector3.up * centerHeight;
            // 先藏起來，由 Update 依平台位置決定要不要長出來，避免第一幀整張地圖的球都閃一下。
            trap.transform.localScale = Vector3.zero;
            trap.SetActive(false);
            traps.Add(new Trap { visual = trap.transform, center = center, x = x, y = y, shown = 0f });
        }
    }

    public void ClearMap()
    {
        foreach (var trap in traps)
        {
            trap.visual.gameObject.SetActive(false);
            Destroy(trap.visual.gameObject);
        }

        traps.Clear();
        motionPhase = 0f;
        spinAngle = 0f;
        nextHitAt = 0f;
    }

    private GameObject CreateTrap(int x, int y)
    {
        var trap = new GameObject($"Spike Ball {x},{y}");
        trap.transform.SetParent(transform, false);

        GameObject body = GameObject.CreatePrimitive(PrimitiveType.Sphere);
        body.name = "Body";
        body.transform.SetParent(trap.transform, false);
        body.transform.localScale = Vector3.one * (bodyRadius * 2f);
        body.GetComponent<SphereCollider>().enabled = false;
        Renderer bodyRenderer = body.GetComponent<Renderer>();
        bodyRenderer.sharedMaterial = RuntimeGeometryMaterial.Shared;
        var properties = new MaterialPropertyBlock();
        properties.SetColor("_BaseColor", bodyColor);
        bodyRenderer.SetPropertyBlock(properties);

        if (spikeMesh == null)
            spikeMesh = CreateSpikeMesh();
        properties.SetColor("_BaseColor", spikeColor);

        foreach (Vector3 direction in SpikeDirections)
        {
            var spike = new GameObject("Spike", typeof(MeshFilter), typeof(MeshRenderer));
            spike.transform.SetParent(trap.transform, false);
            // 底面從球身內部長出。共用的錐形網格在這裡縮放成指定尺寸。
            spike.transform.localPosition = direction * (bodyRadius * 0.75f);
            spike.transform.localRotation = Quaternion.FromToRotation(Vector3.up, direction);
            float halfWidth = bodyRadius * 0.32f;
            spike.transform.localScale = new Vector3(halfWidth, spikeLength, halfWidth);
            spike.GetComponent<MeshFilter>().sharedMesh = spikeMesh;
            MeshRenderer renderer = spike.GetComponent<MeshRenderer>();
            renderer.sharedMaterial = bodyRenderer.sharedMaterial;
            renderer.SetPropertyBlock(properties);
        }

        return trap;
    }

    private static Mesh CreateSpikeMesh()
    {
        // 一根刺是四面錐，原點在底面中央，頂點朝正 Y。底面藏在球內。
        const float halfWidth = 1f;
        Vector3 tip = Vector3.up;
        var corners = new[]
        {
            new Vector3(-halfWidth, 0f, -halfWidth), new Vector3(halfWidth, 0f, -halfWidth),
            new Vector3(halfWidth, 0f, halfWidth), new Vector3(-halfWidth, 0f, halfWidth)
        };

        // 每個面有自己的頂點，RecalculateNormals 就會保留尖刺的稜角。
        var vertices = new Vector3[12];
        var triangles = new int[vertices.Length];
        for (int side = 0; side < corners.Length; side++)
        {
            int start = side * 3;
            vertices[start] = corners[side];
            vertices[start + 1] = tip;
            vertices[start + 2] = corners[(side + 1) % corners.Length];
            triangles[start] = start;
            triangles[start + 1] = start + 1;
            triangles[start + 2] = start + 2;
        }

        var mesh = new Mesh { name = "Trap Spike", vertices = vertices, triangles = triangles };
        mesh.RecalculateNormals();
        return mesh;
    }

    private void Update()
    {
        if (traps.Count == 0)
            return;

        // 每幀累積相位，調整週期只會改變接下來的速度，不會讓球瞬間跳到另一處。
        const float fullTurn = 2f * Mathf.PI;
        float delta = Time.unscaledDeltaTime;
        motionPhase = Mathf.Repeat(motionPhase + delta * fullTurn / Mathf.Max(0.1f, cycleSeconds), fullTurn);
        spinAngle = Mathf.Repeat(spinAngle + delta * spinDegreesPerSecond, 360f);
        float allowedTravel = Mathf.Max(0f, MapGrid.CellSpacing / 2f - trapRadius);
        float travelRadius = Mathf.Min(MapGrid.CellSpacing * travelFraction, allowedTravel);

        for (int i = 0; i < traps.Count; i++)
        {
            var trap = traps[i];
            float phase = motionPhase + i * 0.7f;
            float travel = Mathf.Sin(phase) * travelRadius;
            // Mixed 依照 T 格出現的順序分配軌跡。其餘選項會讓整張地圖使用同一種軌跡。
            MotionPattern activePattern = pattern == MotionPattern.Mixed ? (MotionPattern)(i % 3 + 1) : pattern;
            Vector3 horizontalOffset = activePattern switch
            {
                MotionPattern.Horizontal => Vector3.right * travel,
                MotionPattern.Diagonal => DiagonalDirection * travel,
                _ => new Vector3(Mathf.Cos(phase) * travelRadius, 0f, travel)
            };
            float height = centerHeight + Mathf.Sin(phase * 2f) * bobDistance;
            trap.visual.localPosition = trap.center + horizontalOffset + Vector3.up * height;
            trap.visual.localRotation = Quaternion.Euler(0f, spinAngle, 0f);
        }

        UpdateVisibility(delta);
    }

    private void UpdateVisibility(float delta)
    {
        // 遊戲中只顯示平台周圍的球；一局結束（OVER）全部顯示，讓玩家看整張地圖。
        // 只改畫面：球的位置照常更新，LateUpdate 的碰撞也照常判斷（範圍外的球本來就撞不到平台上的玩家）。
        string stage = server != null ? server.Stage : null;
        bool showAll = stage == "OVER" || platformRider == null;
        bool roundActive = stage != null && stage != "IDLE" && stage != "OVER";
        int platformX = 0;
        int platformY = 0;
        bool hasPlatformCell = roundActive && platformRider != null &&
                               TryGetCell(transform.InverseTransformPoint(platformRider.transform.position),
                                   out platformX, out platformY);

        float step = delta / Mathf.Max(0.01f, fadeSeconds);
        foreach (Trap trap in traps)
        {
            bool visible = showAll ||
                           (hasPlatformCell &&
                            Mathf.Abs(trap.x - platformX) <= visibleRange &&
                            Mathf.Abs(trap.y - platformY) <= visibleRange);
            float target = visible ? 1f : 0f;
            if (Mathf.Approximately(trap.shown, target) && trap.visual.gameObject.activeSelf == visible)
                continue;

            trap.shown = Mathf.MoveTowards(trap.shown, target, step);
            // 用大小做淡入淡出：材質是不透明的，改透明度要換材質，縮放比較簡單也不影響碰撞。
            trap.visual.localScale = Vector3.one * Mathf.SmoothStep(0f, 1f, trap.shown);
            bool active = trap.shown > 0f;
            if (trap.visual.gameObject.activeSelf != active)
                trap.visual.gameObject.SetActive(active);
        }
    }

    // 把 MapRoot 區域座標換回地圖格子，是 MapGrid.CellLocalPosition 的反過來：
    // x = 欄（0～7，左到右），y = 列（0 在最上面、離起點最遠）。超出地圖就回傳 false。
    private static bool TryGetCell(Vector3 localPosition, out int x, out int y)
    {
        x = Mathf.RoundToInt(localPosition.x / MapGrid.CellSpacing + (MapGrid.Size - 1) / 2f);
        y = Mathf.RoundToInt(MapGrid.Size - 1 - (localPosition.z - 2f) / MapGrid.CellSpacing);
        return x >= 0 && x < MapGrid.Size && y >= 0 && y < MapGrid.Size;
    }

    private void LateUpdate()
    {
        // 等平台、玩家和尖刺球都完成這一幀的移動，再檢查墜落和重疊。
        string stage = server != null ? server.Stage : null;
        bool roundActive = stage != null && stage != "IDLE" && stage != "OVER";
        UpdateTestFloor(roundActive && platformRider != null);
        if (!roundActive)
            return;

        float now = Time.unscaledTime;
        if (platformRider != null && platformRider.TryRespawnAfterFall(fallDistance))
        {
            // 先把玩家送回平台。探索階段才會扣失誤，墜落和尖刺球共用無敵時間。
            TryApplyHit(now);
            return;
        }

        if (traps.Count == 0 || stage != "EXPLORE" ||
            playerBody == null || !playerBody.enabled || now < nextHitAt)
            return;

        Transform bodyTransform = playerBody.transform;
        Vector3 capsuleCenter = bodyTransform.TransformPoint(playerBody.center);
        Vector3 up = bodyTransform.up;
        Vector3 scale = bodyTransform.lossyScale;
        float bodyWorldRadius = playerBody.radius * Mathf.Max(Mathf.Abs(scale.x), Mathf.Abs(scale.z));
        float halfSegment = Mathf.Max(0f, playerBody.height * Mathf.Abs(scale.y) / 2f - bodyWorldRadius);
        float contactRadius = bodyWorldRadius + trapRadius;

        foreach (var trap in traps)
        {
            // 將球心投影到膠囊中心線上，並限制在中心線的上下端點之間。
            // 如果最近兩點的距離小於兩個半徑之和，尖刺球就碰到了玩家。
            Vector3 toTrap = trap.visual.position - capsuleCenter;
            float projection = Mathf.Clamp(Vector3.Dot(toTrap, up), -halfSegment, halfSegment);
            if ((toTrap - up * projection).sqrMagnitude <= contactRadius * contactRadius && TryApplyHit(now))
                return;
        }
    }

    private bool TryApplyHit(float now)
    {
        if (now < nextHitAt || !server.TryReportTrapHit())
            return false;

        nextHitAt = now + invulnerabilitySeconds;
        return true;
    }

    private void UpdateTestFloor(bool hide)
    {
        if (testFloor == null)
            return;

        if (hide && !restoreTestFloor && testFloor.activeSelf)
        {
            restoreTestFloor = true;
            testFloor.SetActive(false);
        }
        else if (!hide && restoreTestFloor)
        {
            restoreTestFloor = false;
            testFloor.SetActive(true);
        }
    }

    private void OnDisable()
    {
        UpdateTestFloor(false);
    }

    private void OnDestroy()
    {
        if (spikeMesh != null)
            Destroy(spikeMesh);
    }
}
