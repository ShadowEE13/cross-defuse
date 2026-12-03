using UnityEngine;
using UnityEngine.XR.Interaction.Toolkit.Interactables;

// 掛在 SyncLock GameObject。把 Quest 控制器選取把手的動作轉成同步鎖的 0～100。
public sealed class VrSyncLever : MonoBehaviour
{
    // 由平台中心量起，將鎖先放在出口平台前方的手部高度。
    private static readonly Vector3 LockOffset = new Vector3(0f, 1.1f, 0.65f);
    private const float MinAngle = -70f;
    private const float MaxAngle = 70f;

    // CountdownText 上的 ServerCountdown，負責同步階段和傳送 LEVER。
    [SerializeField] private ServerCountdown server;
    // Moving Platform 的 Transform。進入 SYNC 時伺服器已判定平台抵達出口。
    [SerializeField] private Transform platform;
    // LeverHandle 上的 XR Simple Interactable，提供目前選取把手的控制器。
    [SerializeField] private XRSimpleInteractable handle;

    // LeverPivot 是把手的父物件。旋轉支點會帶著把手一起轉。
    private Transform leverPivot;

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
    }

    private void LateUpdate()
    {
        // 同步和拔線階段才顯示把手。只有同步階段連線正常時，控制器才能選取它。
        bool visible = server.Stage == "SYNC" || server.Stage == "DEFUSE";
        if (leverPivot.gameObject.activeSelf != visible)
            leverPivot.gameObject.SetActive(visible);
        if (!visible)
            return;

        transform.position = platform.position + LockOffset;
        bool canMove = server.CanMoveLever;
        if (handle.enabled != canMove)
            handle.enabled = canMove;

        if (canMove && handle.interactorsSelecting.Count > 0)
        {
            // attachPoint 是目前選取把手的控制器提供的世界座標。
            Transform attachPoint = handle.interactorsSelecting[0].GetAttachTransform(handle);
            Vector3 direction = transform.InverseTransformPoint(attachPoint.position) - leverPivot.localPosition;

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

        // 把 0～100 還原成顯示角度。滑鼠測試版和控制器都共用同一個 LeverPosition。
        float displayedAngle = Mathf.Lerp(MinAngle, MaxAngle, server.LeverPosition / 100f);
        // 繞 Z 軸擺動，讓把手從起始到結束都朝向玩家，而不會伸進相機。
        leverPivot.localRotation = Quaternion.Euler(0f, 0f, -displayedAngle);
    }
}
