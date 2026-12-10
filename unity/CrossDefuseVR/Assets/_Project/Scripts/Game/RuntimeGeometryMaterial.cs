using UnityEngine;

internal static class RuntimeGeometryMaterial
{
    private static Material shared;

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
}
