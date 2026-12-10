using UnityEngine;

// 掛在 MapRoot 上。收到樹莓派的地圖資料後，在 MapRoot 底下建立格子。
public sealed class MapGrid : MonoBehaviour
{
    // Size 是每一邊的格數。8 欄 × 8 列，總共 64 格。
    internal const int Size = 8;
    // 相鄰格子中心的距離，讓 1.65 公尺寬的平台能放進 1.8 公尺的格子。
    internal const float CellSpacing = 1.8f;
    private const float TileWidth = CellSpacing - 0.04f;

    // tiles[i] 存第 i 格的 Renderer，讓之後收到新地圖時能直接更新顏色。
    // 陣列索引跟 MAP 字串的字元順序相同：從左到右，再由上往下。
    private Renderer[] tiles;
    // 這局的 64 個格子字元，讓線索能查到自己的位置。
    private string currentCells;
    private bool mapVisible;
    private TrapField trapField;

    private void Awake()
    {
        trapField = GetComponent<TrapField>();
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

        // colors 存要套用到單一 Renderer 的材質屬性。每次只改它的底色，
        // 再用 SetPropertyBlock 套到該格，讓所有格子可以共用同一份材質。
        var colors = new MaterialPropertyBlock();
        for (int index = 0; index < currentCells.Length; index++)
        {
            // index 同時用來讀 MAP 字元和找對應的 Renderer。
            // 條件 ? A : B 在條件成立時選 A，否則選 B。目前只有出口用綠色。
            Color color = currentCells[index] == 'E' ? Color.green : Color.gray;
            colors.SetColor("_BaseColor", color);
            tiles[index].SetPropertyBlock(colors);
            tiles[index].enabled = true;
        }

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
        }
        if (trapField != null)
            trapField.ClearMap();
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
            // 方塊厚 0.02，中心在 Y = 0.01，所以底面剛好貼地。
            tile.transform.localScale = new Vector3(TileWidth, 0.02f, TileWidth);

            // 格子只用來顯示地圖，沿用場景原有的地板碰撞。
            tile.GetComponent<BoxCollider>().enabled = false;
            tiles[index] = tile.GetComponent<Renderer>();
            tiles[index].sharedMaterial = tileMaterial;
        }
    }
}
