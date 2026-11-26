using UnityEngine;

[RequireComponent(typeof(ServerCountdown))]
public sealed class DesktopRoundControls : MonoBehaviour
{
    private enum RoundAction
    {
        None,
        Start,
        Reset
    }

    private ServerCountdown server;
    private RoundAction pendingConfirmation;
    private GUIStyle wrappedLabel;

    private void Awake()
    {
        server = GetComponent<ServerCountdown>();
    }

    private void OnDisable()
    {
        pendingConfirmation = RoundAction.None;
    }

    private void OnGUI()
    {
        const float margin = 16f;
        float width = Mathf.Min(340f, Screen.width - margin * 2);
        if (width <= 0)
            return;

        if (wrappedLabel == null)
            wrappedLabel = new GUIStyle(GUI.skin.label) { wordWrap = true };

        bool confirming = pendingConfirmation != RoundAction.None;
        var panel = new Rect(margin, margin, width, confirming ? 142f : 72f);
        GUILayout.BeginArea(panel, GUI.skin.box);
        GUILayout.Label(GetStatus(), wrappedLabel);
        if (confirming)
            DrawConfirmation();
        else
            DrawControls();
        GUILayout.EndArea();
    }

    private string GetStatus()
    {
        if (!server.IsConnected)
            return "Waiting for server...";
        if (server.IsCommandPending)
            return "Waiting for server reply...";
        return server.CanStartRound ? "Ready to start" : "Round in progress";
    }

    private void DrawControls()
    {
        GUILayout.BeginHorizontal();
        if (DrawButton("Start", server.CanStartRound))
            Request(RoundAction.Start);
        if (DrawButton("Reset", server.CanResetRound))
            Request(RoundAction.Reset);
        GUILayout.EndHorizontal();
    }

    private void DrawConfirmation()
    {
        GUILayout.Label(
            "Reconnect any removed wires. If the key compartment opened, turn the key OFF and return it.",
            wrappedLabel);

        bool canConfirm = pendingConfirmation == RoundAction.Start ? server.CanStartRound : server.CanResetRound;
        GUILayout.BeginHorizontal();
        if (DrawButton("Confirm", canConfirm) && Send(pendingConfirmation, true))
            pendingConfirmation = RoundAction.None;
        if (DrawButton("Cancel", true))
            pendingConfirmation = RoundAction.None;
        GUILayout.EndHorizontal();
    }

    private void Request(RoundAction action)
    {
        if (server.RequiresPhysicalResetConfirmation)
            pendingConfirmation = action;
        else
            Send(action, false);
    }

    private bool Send(RoundAction action, bool physicalResetConfirmed)
    {
        return action == RoundAction.Start
            ? server.TryStartRound(physicalResetConfirmed)
            : server.TryResetRound(physicalResetConfirmed);
    }

    private static bool DrawButton(string label, bool allowed)
    {
        bool wasEnabled = GUI.enabled;
        GUI.enabled = wasEnabled && allowed;
        bool pressed = GUILayout.Button(label, GUILayout.Height(30f));
        GUI.enabled = wasEnabled;
        return pressed;
    }
}
