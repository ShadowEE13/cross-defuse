using System.Collections.Generic;
using UnityEngine;
using UnityEngine.Rendering;

// 掛在 MapRoot 上。收到樹莓派的地圖資料後，在 MapRoot 底下建立格子。
public sealed class MapGrid : MonoBehaviour
{
    // Size 是每一邊的格數。8 欄 × 8 列，總共 64 格。
    internal const int Size = 8;
    // 相鄰格子中心的距離，讓 1.65 公尺寬的平台能放進 1.8 公尺的格子。
    internal const float CellSpacing = 1.8f;
    private const float TileWidth = CellSpacing - 0.04f;
    // 每格頂面底下再接一塊往下延伸的石板，開局後地板隱藏時，格子看起來是懸在深淵上。
    // 頂面高度和厚度都沒變（頂面在 0.02 m），平台位置和碰撞不受影響。
    private const float SlabDepth = 0.4f;
    private const float SlabWidth = CellSpacing - 0.1f;
    private static readonly Color SlabColor = new Color(0.10f, 0.11f, 0.14f);
    // 普通格用金屬板貼圖（unity/tools/generate_textures.py 的 tile_plate），不另外染色。
    private static readonly Color TileTint = Color.white;
    // 出口格不吃光，亮度在兩個綠色之間慢慢呼吸，暗的場景和遠處的霧裡也找得到。
    private static readonly Color ExitDim = new Color(0.10f, 0.62f, 0.28f);
    private static readonly Color ExitBright = new Color(0.40f, 1f, 0.58f);
    private const float ExitPulseSeconds = 1.6f;

    // tiles[i] 存第 i 格的 Renderer，讓之後收到新地圖時能直接更新顏色。
    // 陣列索引跟 MAP 字串的字元順序相同：從左到右，再由上往下。
    private Renderer[] tiles;
    // 64 塊石板合成的一個網格，只多一次繪製。
    private Renderer slabs;
    // 這局的出口格，LateUpdate 讓它們呼吸。
    private readonly List<Renderer> exitTiles = new List<Renderer>();
    private MaterialPropertyBlock exitPaint;
    // 這局的 64 個格子字元，讓線索能查到自己的位置。
    private string currentCells;
    private bool mapVisible;
    private TrapField trapField;

    private void Awake()
    {
        trapField = GetComponent<TrapField>();
        exitPaint = new MaterialPropertyBlock();
    }

    public void ShowMap(string cells, bool showImmediately)
    {
        // cells 只存 MAP 最後一段的格子字串，不包含 MAP、寬度或高度。
        // 每個字元代表一格，例如 '.' 是普通格，'E' 是出口。
        if (cells == null || cells.Length != Size * Size || cells == currentCells)
            return;

        currentCells = cells;
        mapVisible = false;
        if (showImmediately)
            ShowCurrentMap();
    }

    public void ShowCurrentMap()
    {
        // MAP 可能先於開局的 STATE 到達。遊戲開始後才把暫存的格子畫出來。
        if (currentCells == null || mapVisible)
            return;

        // 第一次才建立方塊。之後收到新一局的 MAP，沿用這 64 個方塊。
        if (tiles == null)
            CreateTiles();

        // colors 存要套用到單一 Renderer 的材質屬性（底色、貼圖），
        // 再用 SetPropertyBlock 套到該格，讓所有格子可以共用同一份材質。
        var colors = new MaterialPropertyBlock();
        Texture2D plate = RuntimeGeometryMaterial.Texture("tile_plate");
        exitTiles.Clear();
        for (int index = 0; index < currentCells.Length; index++)
        {
            // index 同時用來讀 MAP 字元和找對應的 Renderer。出口用不吃光的綠色，其他格用金屬板貼圖。
            Renderer tile = tiles[index];
            if (currentCells[index] == 'E')
            {
                tile.sharedMaterial = RuntimeGeometryMaterial.Unlit;
                RuntimeGeometryMaterial.Paint(tile, colors, ExitBright);
                exitTiles.Add(tile);
            }
            else
            {
                tile.sharedMaterial = RuntimeGeometryMaterial.Shared;
                RuntimeGeometryMaterial.Paint(tile, colors, TileTint, plate);
            }
            // 密室版：地板是雷射（EscapeRoom 畫的），只有出口格是實體的綠色台子；其他格和石板不顯示。
            // 格子物件照樣保留，TryGetCellCenter 等位置查詢不受影響。
            tile.enabled = currentCells[index] == 'E';
        }
        slabs.enabled = false;

        if (trapField != null)
            trapField.ShowMap(currentCells);
        mapVisible = true;
    }

    public void ForgetMap()
    {
        currentCells = null;
        mapVisible = false;
        // 等這一局的新 MAP 時，把上一局的格子和出口藏起來。
        if (tiles != null)
        {
            foreach (Renderer tile in tiles)
                tile.enabled = false;
            slabs.enabled = false;
        }
        exitTiles.Clear();
        if (trapField != null)
            trapField.ClearMap();
    }

    private void LateUpdate()
    {
        if (!mapVisible || exitTiles.Count == 0)
            return;

        // 0～1 的正弦波，週期 ExitPulseSeconds。
        float wave = 0.5f + 0.5f * Mathf.Sin(Time.unscaledTime * (2f * Mathf.PI / ExitPulseSeconds));
        exitPaint.SetColor("_BaseColor", Color.Lerp(ExitDim, ExitBright, wave));
        foreach (Renderer tile in exitTiles)
            tile.SetPropertyBlock(exitPaint);
    }

    public bool TryGetCellCenter(char symbol, out Vector3 center)
    {
        // IndexOf 回傳符號在 MAP 裡的索引。找不到或還沒收到 MAP 時，回傳 false。
        int index = mapVisible ? currentCells.IndexOf(symbol) : -1;
        center = index >= 0 ? tiles[index].transform.position : Vector3.zero;
        return index >= 0;
    }

    internal static Vector3 CellLocalPosition(int x, int y, float height)
    {
        // 八欄以 X = 0 為中心。最底一列仍在 Z = 2，往上一列增加一個格距。
        float worldX = (x - (Size - 1) / 2f) * CellSpacing;
        float worldZ = 2f + (Size - 1 - y) * CellSpacing;
        return new Vector3(worldX, height, worldZ);
    }

    private void CreateTiles()
    {
        tiles = new Renderer[Size * Size];
        Material tileMaterial = RuntimeGeometryMaterial.Shared;

        for (int index = 0; index < tiles.Length; index++)
        {
            // x 是欄號，y 是列號，兩者都從 0 開始。
            // 例如 index = 11 時，11 % 8 的餘數是 3，11 / 8 的整數結果是 1，
            // 所以這格的地圖座標是 (3, 1)。
            int x = index % Size;
            int y = index / Size;

            // tile 存這一格的 Cube。transform 是掛著本腳本的 MapRoot。
            // SetParent 的第二個參數 false 讓我們用相對於 MapRoot 的座標擺放方塊。
            GameObject tile = GameObject.CreatePrimitive(PrimitiveType.Cube);
            tile.name = $"Tile {x},{y}";
            tile.transform.SetParent(transform, false);

            // 與平台及尖刺球共用相同的格子座標，讓畫面上的物件保持對齊。
            tile.transform.localPosition = CellLocalPosition(x, y, 0.01f);

            // 格子之間留 0.04 公尺的縫，方便看出格線。
            // 方塊厚 0.02，中心在 Y = 0.01，所以底面剛好貼地；底下的石板由 CreateSlabs 補上。
            tile.transform.localScale = new Vector3(TileWidth, 0.02f, TileWidth);

            // 格子只用來顯示地圖，沿用場景原有的地板碰撞。
            tile.GetComponent<BoxCollider>().enabled = false;
            tiles[index] = tile.GetComponent<Renderer>();
            tiles[index].sharedMaterial = tileMaterial;
            tiles[index].shadowCastingMode = ShadowCastingMode.Off;
        }

        CreateSlabs();
    }

    private void CreateSlabs()
    {
        // 借內建 Cube 的網格，把 64 塊石板合成一個網格。石板頂面貼在格子頂面下方（Y = 0），往下 SlabDepth。
        GameObject cube = GameObject.CreatePrimitive(PrimitiveType.Cube);
        Mesh cubeMesh = cube.GetComponent<MeshFilter>().sharedMesh;
        var parts = new CombineInstance[Size * Size];
        var slabSize = new Vector3(SlabWidth, SlabDepth, SlabWidth);
        for (int index = 0; index < parts.Length; index++)
        {
            Vector3 center = CellLocalPosition(index % Size, index / Size, -SlabDepth / 2f);
            parts[index] = new CombineInstance
            {
                mesh = cubeMesh,
                transform = Matrix4x4.TRS(center, Quaternion.identity, slabSize)
            };
        }
        Destroy(cube);

        var mesh = new Mesh { name = "Tile Slabs" };
        mesh.CombineMeshes(parts, true, true);
        var slabObject = new GameObject("Tile Slabs", typeof(MeshFilter), typeof(MeshRenderer));
        slabObject.transform.SetParent(transform, false);
        slabObject.GetComponent<MeshFilter>().sharedMesh = mesh;
        slabs = slabObject.GetComponent<MeshRenderer>();
        slabs.sharedMaterial = RuntimeGeometryMaterial.Shared;
        slabs.shadowCastingMode = ShadowCastingMode.Off;
        RuntimeGeometryMaterial.Paint(slabs, new MaterialPropertyBlock(), SlabColor);
        slabs.enabled = false;
    }
}
