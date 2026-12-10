using UnityEngine;
using UnityEngine.XR.Interaction.Toolkit.Interactables;

// 掛在 SyncLock GameObject。同一支拉桿有兩種用法：
// SYNC 時左右擺動，把 Quest 控制器選取把手的動作轉成同步鎖的 0～100（LEVER）；
// UNLOCK 時當出口拉桿，往玩家拉下到底就由 ServerCountdown 送 SOLVED,UNLOCK。
// 門上的 0～9 刻度盤（SyncDial）也在這裡建立，跟著 SyncLock 一起移動。
public sealed class VrSyncLever : MonoBehaviour
{
    // 由平台中心量起，將鎖放在出口平台前方的手部高度。
    // 高度從 1.1 降到 0.95，讓拉桿（含底座）低於看刻度盤的視線；坐著玩、眼睛比較低時也不會擋到 0～2。
    private static readonly Vector3 LockOffset = new Vector3(0f, 0.95f, 0.65f);
    private const float MinAngle = -70f;
    private const float MaxAngle = 70f;
    // 出口拉桿從直立往玩家倒下的最大角度。拉到 ServerCountdown 的門檻（90%，約 63°）就算拉下。
    private const float PullAngle = 70f;
    // 出口拉桿可以拉時把手變橘色，拉下之後變綠色。
    private static readonly Color UnlockColor = new Color(1f, 0.62f, 0.12f);
    private static readonly Color PulledColor = new Color(0.3f, 0.9f, 0.45f);

    // CountdownText 上的 ServerCountdown，負責同步階段、傳送 LEVER 和 SOLVED,UNLOCK。
    [SerializeField] private ServerCountdown server;
    // Moving Platform 的 Transform。進入 SYNC 時伺服器已判定平台抵達出口。
    [SerializeField] private Transform platform;
    // LeverHandle 上的 XR Simple Interactable，提供目前選取把手的控制器。
    [SerializeField] private XRSimpleInteractable handle;
    // 固定底座是 SyncLock 的子物件，和 LeverPivot 同層，會跟著鎖移動。
    [SerializeField] private GameObject leverBase;

    // LeverPivot 是把手的父物件。旋轉支點會帶著把手一起轉。
    private Transform leverPivot;
    // 把手的 Renderer 和顏色。用 MaterialPropertyBlock 換色，不會改到共用的材質。
    private Renderer handleRenderer;
    private MaterialPropertyBlock handleColor;
    // 目前套在把手上的顏色：0 材質原色、1 橘色、2 綠色。只在改變時才重新設定。
    private int appliedTint;
    // 出口拉桿從抓住那一刻開始算：記下是哪個控制器抓的、當時手的角度和拉桿已經拉了多少，
    // 之後只加上手轉過的角度。用射線從遠處抓時，控制器本來就在拉桿前下方，
    // 如果直接用手的角度，會一抓就算拉到底。
    private object exitGrabber;
    private float exitGrabAngle;
    private float exitGrabPull;

    private void Awake()
    {
        if (server == null || platform == null || handle == null ||
            handle.transform.parent == null || handle.transform.parent.parent != transform)
        {
            Debug.LogWarning("Assign Server, Platform and Handle, and place LeverHandle under SyncLock/LeverPivot.", this);
            enabled = false;
            return;
        }

        leverPivot = handle.transform.parent;
        leverPivot.gameObject.SetActive(false);
        if (leverBase != null)
            leverBase.SetActive(false);

        handleRenderer = handle.GetComponent<Renderer>();
        handleColor = new MaterialPropertyBlock();

        // 刻度盤在執行時建立成 SyncLock 的子物件，不用改場景。
        gameObject.AddComponent<SyncDial>().Initialize(server);
    }

    private void LateUpdate()
    {
        string stage = server.Stage;
        bool syncing = stage == "SYNC";
        // UNLOCK、FINAL 時當出口拉桿。FINAL 代表伺服器已收到拉下，畫成拉到底。
        bool exitLever = stage == "UNLOCK" || stage == "FINAL";
        // 密室版：DEFUSE 時拉桿已經在房間 2 的籠子裡，看得到但鎖著（直立、紅色、不能抓）。
        bool caged = stage == "DEFUSE" && EscapeRoom.IsActive;
        // 底座和把手在同步和結尾階段一起顯示。只有 SYNC 或 UNLOCK 可以操作把手。
        // 沒有密室時，DEFUSE 先收起來，不然直立的拉桿會擋在拔線規則牌前面；UNLOCK 再出現當出口拉桿。
        bool visible = syncing || exitLever || caged;
        if (leverPivot.gameObject.activeSelf != visible)
            leverPivot.gameObject.SetActive(visible);
        if (leverBase != null && leverBase.activeSelf != visible)
            leverBase.SetActive(visible);
        if (!visible)
            return;

        // 密室版：SYNC 時在門旁牆上的控制台（EscapeRoom 提供位置）；沒有密室時照原本擺在平台前面。
        transform.position = EscapeRoom.TryGetLeverPivot(stage, out Vector3 pivot) ? pivot : platform.position + LockOffset;
        bool canMove = syncing ? server.CanMoveLever : server.CanPullUnlockLever;
        if (handle.enabled != canMove)
            handle.enabled = canMove;

        bool selected = canMove && handle.interactorsSelecting.Count > 0;
        if (selected)
        {
            var interactor = handle.interactorsSelecting[0];
            // attachPoint 是目前選取把手的控制器提供的世界座標。
            Transform attachPoint = interactor.GetAttachTransform(handle);
            Vector3 direction = transform.InverseTransformPoint(attachPoint.position) - leverPivot.localPosition;
            if (syncing)
                ReadSyncLever(direction);
            else
                ReadExitLever(interactor, direction);
        }

        // 放開、拉下後不能再抓、或不是出口拉桿時，下一次抓住要重新記起點。
        if (!selected || syncing)
            exitGrabber = null;

        if (caged)
        {
            leverPivot.localRotation = Quaternion.identity;
            SetTint(0);
        }
        else if (exitLever)
        {
            float pull = stage == "FINAL" ? 1f : server.UnlockPull / 100f;
            // 繞 X 軸倒向玩家。負的角度讓把手頂端朝 -Z，也就是站在平台上的玩家。
            leverPivot.localRotation = Quaternion.Euler(-PullAngle * pull, 0f, 0f);
            SetTint(stage == "FINAL" || server.IsUnlockLeverPulled ? 2 : 1);
        }
        else
        {
            // 把 0～100 還原成顯示角度。滑鼠測試版和控制器都共用同一個 LeverPosition。
            float displayedAngle = Mathf.Lerp(MinAngle, MaxAngle, server.LeverPosition / 100f);
            // 繞 Z 軸擺動，讓把手從起始到結束都朝向玩家，而不會伸進相機。
            leverPivot.localRotation = Quaternion.Euler(0f, 0f, -displayedAngle);
            SetTint(0);
        }
    }

    // direction 是控制器相對支點的位置（SyncLock 的區域座標）。
    private void ReadSyncLever(Vector3 direction)
    {
        // 只讀取面板平面上的左右（X）和上下（Y）。手靠近支點時保留上一個值。
        if (direction.y > 0f && direction.x * direction.x + direction.y * direction.y > 0.0001f)
        {
            // atan2 取得從正 Y 往右（正 X）傾斜的角度，並用 Rad2Deg 換成度數。
            float angle = Mathf.Atan2(direction.x, direction.y) * Mathf.Rad2Deg;
            // InverseLerp 把角度換成 0～1 的進度，也會把超出範圍的值限制在兩端。
            float travel = Mathf.InverseLerp(MinAngle, MaxAngle, angle);
            server.SetLeverPosition(Mathf.RoundToInt(travel * 100f));
        }
    }

    private void ReadExitLever(object interactor, Vector3 direction)
    {
        // 只讀取側面的前後（Z）和上下（Y）。手往玩家（-Z）拉、往下壓，角度就變大。手靠近支點時不動。
        if (direction.y * direction.y + direction.z * direction.z <= 0.0001f)
            return;

        float angle = Mathf.Atan2(-direction.z, direction.y) * Mathf.Rad2Deg;
        if (!ReferenceEquals(interactor, exitGrabber))
        {
            // 剛抓住（或換了另一隻手）：只記下起點，這一幀拉桿不動。
            exitGrabber = interactor;
            exitGrabAngle = angle;
            exitGrabPull = server.UnlockPull / 100f;
            return;
        }

        // DeltaAngle 取兩個角度之間最短的差，手繞過支點正下方時不會跳 360°。
        float travel = exitGrabPull + Mathf.DeltaAngle(exitGrabAngle, angle) / PullAngle;
        server.SetUnlockPull(Mathf.RoundToInt(Mathf.Clamp01(travel) * 100f));
    }

    private void SetTint(int tint)
    {
        if (tint == appliedTint || handleRenderer == null)
            return;

        appliedTint = tint;
        // 清空後再設定。tint 0 時保持空的，把手就回到材質原本的顏色。
        handleColor.Clear();
        if (tint != 0)
            handleColor.SetColor("_BaseColor", tint == 1 ? UnlockColor : PulledColor);
        handleRenderer.SetPropertyBlock(handleColor);
    }
}
