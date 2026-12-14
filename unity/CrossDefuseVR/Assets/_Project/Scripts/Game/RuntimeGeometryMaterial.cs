using System.Collections.Generic;
using UnityEngine;

internal static class RuntimeGeometryMaterial
{
    private static Material shared;
    private static Material unlit;
    private static readonly Dictionary<string, Texture2D> textures = new Dictionary<string, Texture2D>();

    // Player 會一併打包 Resources 的材質，執行時建立的模型可以直接共用。
    internal static Material Shared
    {
        get
        {
            if (shared == null)
                shared = Resources.Load<Material>("CrossDefuseRuntimeGeometry");
            return shared;
        }
    }

    // 不受光照的材質（URP Unlit）：刻度盤、規則牌底板、出口格、深淵底。
    // 場景調暗以後亮度也不變，遊戲資訊不會因為氣氛變得看不清楚。讀不到時退回一般材質。
    internal static Material Unlit
    {
        get
        {
            if (unlit == null)
                unlit = Resources.Load<Material>("CrossDefuseRuntimeUnlit");
            return unlit != null ? unlit : Shared;
        }
    }

    // 讀 Resources/Textures 底下的貼圖（unity/tools/generate_textures.py 產生）。
    // 找不到時回傳 null，呼叫的地方只設顏色，物件維持原本的純色。
    internal static Texture2D Texture(string textureName)
    {
        if (!textures.TryGetValue(textureName, out Texture2D texture))
        {
            texture = Resources.Load<Texture2D>("Textures/" + textureName);
            // 格子、平台常常是斜著看，開一點各向異性過濾，遠處的線條不會糊掉。
            if (texture != null)
                texture.anisoLevel = 4;
            textures[textureName] = texture;
        }
        return texture;
    }

    // 用 MaterialPropertyBlock 設底色和貼圖。所有物件共用同一份材質，各自的顏色、貼圖放在 block 裡。
    internal static void Paint(Renderer target, MaterialPropertyBlock block, Color color, Texture2D texture = null)
    {
        block.Clear();
        block.SetColor("_BaseColor", color);
        if (texture != null)
            block.SetTexture("_BaseMap", texture);
        target.SetPropertyBlock(block);
    }
}
