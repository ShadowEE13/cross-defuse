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

    // 每顆球保留原本那一格的中心位置。晃動時從中心算偏移，避免累加後飄出格子。
    private readonly List<(Transform visual, Vector3 center)> traps = new();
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
            traps.Add((trap.transform, center));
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
