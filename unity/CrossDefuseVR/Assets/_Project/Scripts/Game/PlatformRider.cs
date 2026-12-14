using UnityEngine;
using UnityEngine.XR.Interaction.Toolkit.Locomotion.Gravity;

// 掛在 Moving Platform 上。開局時把玩家放到平台中央，之後平滑移動平台並帶著玩家。
public sealed class PlatformRider : MonoBehaviour
{
    // XR Origin 是頭盔及控制器的共同座標原點。移動它會保留玩家相對於平台的動作。
    [SerializeField] private Transform xrOrigin;
    // 平台頂面中央的出生點。這個子物件會隨平台移動。
    [SerializeField] private Transform riderSpawn;
    // 每格的移動秒數，預設配合伺服器的 game.move_time_ms = 1000。
    [SerializeField, Min(0.01f)] private float moveDuration = 1f;

    // 頭盔相機用來對準玩家的水平位置。沒有相機時用 XR Origin 的水平位置。
    private Camera riderCamera;
    private GravityProvider gravityProvider;
    private bool hasRoundPosition;
    private bool moving;
    // 平台正在往下一格移動。音效用來播移動聲。
    public bool IsMoving => moving;
    private Vector3 startPosition;
    private Vector3 targetPosition;
    private float elapsed;
    // 場景裡平台和 XR Origin 一開始的位置。回到待機（IDLE）時放回這裡，跟剛按 Play 時一樣。
    private Vector3 homePlatformPosition;
    private Vector3 homeOriginPosition;
    private Quaternion homeOriginRotation;

    private void Awake()
    {
        homePlatformPosition = transform.localPosition;
        if (xrOrigin != null)
        {
            riderCamera = xrOrigin.GetComponentInChildren<Camera>(true);
            gravityProvider = xrOrigin.GetComponentInChildren<GravityProvider>(true);
            homeOriginPosition = xrOrigin.position;
            homeOriginRotation = xrOrigin.rotation;
        }
    }

    public void ResetRound()
    {
        // 下次收到遊戲中的座標時，先在新起點放下平台和玩家。
        hasRoundPosition = false;
        moving = false;
    }

    public void ReturnHome()
    {
        // RESET 回到待機時，平台不要停在上一局最後的格子：平台和玩家都回到場景的起始位置。
        // 待機時 TrapField 會把測試地板（Plane）顯示回來，玩家站在地板上，平台在前方。
        ResetRound();
        transform.localPosition = homePlatformPosition;
        if (xrOrigin == null)
            return;

        // 轉向也還原，玩家回到起點時面向地圖（+Z）。
        xrOrigin.SetPositionAndRotation(homeOriginPosition, homeOriginRotation);
        if (gravityProvider != null)
            gravityProvider.ResetFallForce();
    }

    public void SetTarget(Vector3 position)
    {
        if (!hasRoundPosition)
        {
            hasRoundPosition = true;
            targetPosition = position;
            transform.localPosition = position;
            SpawnRider();
            return;
        }

        // STATE 會週期性重送同一個座標。相同的目標不用重開一次動畫。
        if (targetPosition == position)
            return;

        startPosition = transform.localPosition;
        targetPosition = position;
        elapsed = 0f;
        moving = true;
    }

    public bool TryRespawnAfterFall(float fallDistance)
    {
        // 用玩家腳下的 XR Origin 判斷是否真的掉到平台下方，蹲低或探頭不會觸發。
        if (!hasRoundPosition || xrOrigin == null || riderSpawn == null ||
            xrOrigin.position.y > riderSpawn.position.y - fallDistance)
            return false;

        SpawnRider();
        return true;
    }

    private void SpawnRider()
    {
        if (xrOrigin == null || riderSpawn == null)
            return;

        // X、Z 對準頭盔目前的水平位置。Y 以腳下的原點為準，保留頭盔原有的高度。
        Vector3 head = riderCamera != null ? riderCamera.transform.position : xrOrigin.position;
        var feet = new Vector3(head.x, xrOrigin.position.y, head.z);
        xrOrigin.position += riderSpawn.position - feet;
        if (gravityProvider != null)
            gravityProvider.ResetFallForce();
    }

    private void Update()
    {
        if (!moving)
            return;

        // elapsed 是這一格已經移動的秒數，progress 是從 0 到 1 的完成比例。
        elapsed += Time.unscaledDeltaTime;
        float progress = Mathf.Clamp01(elapsed / Mathf.Max(0.01f, moveDuration));
        Vector3 previousPosition = transform.position;
        transform.localPosition = Vector3.Lerp(startPosition, targetPosition, progress);

        // 每幀將 XR Origin 移動相同的世界座標差值，保留玩家轉頭和移動的追蹤資料。
        if (xrOrigin != null && riderSpawn != null)
            xrOrigin.position += transform.position - previousPosition;

        moving = progress < 1f;
    }
}
