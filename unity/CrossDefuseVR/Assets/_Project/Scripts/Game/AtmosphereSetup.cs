using TMPro;
using UnityEngine;
using UnityEngine.Rendering;

// 場景氣氛裡用程式補上的部分（美術包 ①）。天空、霧、環境光、燈在 Main.unity 的 Lighting 設定裡。
// 進入 Main 場景後自動執行一次，不用掛在任何物件上；其他場景沒有 ServerCountdown，直接略過。
internal static class AtmosphereSetup
{
    // 深淵底：地圖正下方 12 m 的一大片不吃光的平面。開局後地板隱藏，往下看會看到它和格線，
    // 平台移動時有遠近感。再遠的地方被霧（8～35 m）蓋掉，看起來沒有底。
    private const float AbyssDepth = 12f;
    private const float AbyssSize = 160f;
    private static readonly Color AbyssFallbackColor = new Color(0.02f, 0.05f, 0.08f);
    // 倒數改成亮琥珀色加黑邊：天空變暗後原本的深灰字看不到，黑邊讓它在亮的地板上也清楚。
    private static readonly Color CountdownColor = new Color(1f, 0.78f, 0.25f);
    private const float CountdownOutline = 0.2f;

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    private static void Install()
    {
        var server = Object.FindFirstObjectByType<ServerCountdown>();
        if (server == null)
            return;

        StyleCountdown(server.GetComponent<TextMeshPro>());
        var rider = Object.FindFirstObjectByType<PlatformRider>();
        if (rider != null)
            StylePlatform(rider.GetComponent<Renderer>());
        var map = Object.FindFirstObjectByType<MapGrid>();
        CreateAbyss(map != null ? map.transform : null);
    }

    private static void StyleCountdown(TextMeshPro countdown)
    {
        if (countdown == null)
            return;

        countdown.color = CountdownColor;
        countdown.outlineColor = Color.black;
        countdown.outlineWidth = CountdownOutline;
    }

    // 移動平台：鋼板防滑紋＋外圈黃黑警示斜紋（platform_plate）。場景裡的材質不動，執行時才換。
    private static void StylePlatform(Renderer platform)
    {
        Texture2D plate = RuntimeGeometryMaterial.Texture("platform_plate");
        if (platform == null || plate == null)
            return;

        platform.sharedMaterial = RuntimeGeometryMaterial.Shared;
        RuntimeGeometryMaterial.Paint(platform, new MaterialPropertyBlock(), Color.white, plate);
    }

    private static void CreateAbyss(Transform parent)
    {
        GameObject abyss = GameObject.CreatePrimitive(PrimitiveType.Quad);
        abyss.name = "Abyss Floor";
        Object.Destroy(abyss.GetComponent<Collider>());
        if (parent != null)
            abyss.transform.SetParent(parent, false);

        // 中心對準 8×8 地圖的中心。Quad 預設面向 -Z，繞 X 轉 90° 後面向上方。
        float mapCenterZ = 2f + (MapGrid.Size - 1) * MapGrid.CellSpacing / 2f;
        abyss.transform.localPosition = new Vector3(0f, -AbyssDepth, mapCenterZ);
        abyss.transform.localRotation = Quaternion.Euler(90f, 0f, 0f);
        abyss.transform.localScale = Vector3.one * AbyssSize;

        Renderer renderer = abyss.GetComponent<Renderer>();
        renderer.sharedMaterial = RuntimeGeometryMaterial.Unlit;
        renderer.shadowCastingMode = ShadowCastingMode.Off;
        renderer.receiveShadows = false;
        Texture2D glow = RuntimeGeometryMaterial.Texture("abyss_glow");
        RuntimeGeometryMaterial.Paint(renderer, new MaterialPropertyBlock(),
            glow != null ? Color.white : AbyssFallbackColor, glow);
    }
}
