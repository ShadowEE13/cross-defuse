using UnityEngine;

// 掛在 MapRoot 上。收到樹莓派的地圖資料後，在 MapRoot 底下建立格子。
public sealed class MapGrid : MonoBehaviour
{
    // Size 是每一邊的格數。8 欄 × 8 列，總共 64 格。
    internal const int Size = 8;

    // tiles[i] 存第 i 格的 Renderer，讓之後收到新地圖時能直接更新顏色。
    // 陣列索引跟 MAP 字串的字元順序相同：從左到右，再由上往下。
    private Renderer[] tiles;
    // 這局的 64 個格子字元，讓線索能查到自己的位置。
    private string currentCells;
    public bool HasMap => currentCells != null;

    public void ShowMap(string cells)
    {
        // cells 只存 MAP 最後一段的格子字串，不包含 MAP、寬度或高度。
        // 每個字元代表一格，例如 '.' 是普通格，'E' 是出口。
        if (cells == null || cells.Length != Size * Size)
            return;

        currentCells = cells;
        // 第一次才建立方塊。之後收到新一局的 MAP，沿用這 64 個方塊。
        if (tiles == null)
            CreateTiles();

        // colors 存要套用到單一 Renderer 的材質屬性。每次只改它的底色，
        // 再用 SetPropertyBlock 套到該格，讓所有格子可以共用同一份材質。
        var colors = new MaterialPropertyBlock();
        for (int index = 0; index < cells.Length; index++)
        {
            // index 同時用來讀 MAP 字元和找對應的 Renderer。
            // 條件 ? A : B 在條件成立時選 A，否則選 B。目前只有出口用綠色。
            Color color = cells[index] == 'E' ? Color.green : Color.gray;
            colors.SetColor("_BaseColor", color);
            tiles[index].SetPropertyBlock(colors);
        }
    }

    public void ForgetMap()
    {
        currentCells = null;
    }

    public bool TryGetCellCenter(char symbol, out Vector3 center)
    {
        // IndexOf 回傳符號在 MAP 裡的索引。找不到或還沒收到 MAP 時，回傳 false。
        int index = currentCells?.IndexOf(symbol) ?? -1;
        center = index >= 0 ? tiles[index].transform.position : Vector3.zero;
        return index >= 0;
    }

    private void CreateTiles()
    {
        tiles = new Renderer[Size * Size];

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

            // 與 Moving Platform 使用相同的座標換算。
            // x - 3.5 讓八欄在 Unity 的 X = 0 兩側置中。9 - y 讓最底一列
            // 落在 Z = 2，地圖往上一列時 Z 增加 1。Unity 的 Y 是地板高度。
            tile.transform.localPosition = new Vector3(x - 3.5f, 0.01f, 9f - y);

            // 每格間距是 1，方塊寬 0.96，留下 0.04 的縫讓格線看得清楚。
            // 方塊厚 0.02，中心在 Y = 0.01，所以底面剛好貼地。
            tile.transform.localScale = new Vector3(0.96f, 0.02f, 0.96f);

            // 格子只用來顯示地圖，沿用場景原有的地板碰撞。
            tile.GetComponent<BoxCollider>().enabled = false;
            tiles[index] = tile.GetComponent<Renderer>();
        }
    }
}
