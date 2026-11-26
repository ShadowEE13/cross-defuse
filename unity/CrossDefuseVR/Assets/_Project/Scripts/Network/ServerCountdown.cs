using System;
using System.Collections.Generic;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text;
using TMPro;
using UnityEngine;

[RequireComponent(typeof(TextMeshPro))]
public sealed class ServerCountdown : MonoBehaviour
{
    private const int ServerPort = 5005;
    private const int ClientPort = 5006;
    private const int MaxPacketsPerFrame = 32;
    private const float HelloInterval = 1f;
    private const float CommandRetryInterval = 0.2f;
    private const int MaxCommandAttempts = 4; // Initial send plus three retries.
    private const int SyncSolvedBit = 1 << 2;
    private static readonly byte[] Hello = Encoding.ASCII.GetBytes("HELLO\n");
    private static long nextSequence = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();

    [SerializeField] private string serverAddress = "127.0.0.1";

    private TextMeshPro countdownText;
    private UdpClient udp;
    private IPEndPoint serverEndPoint;
    private readonly HashSet<SocketError> reportedSocketErrors = new HashSet<SocketError>();
    private float nextHelloAt;
    private float lastStateAt;
    private int displayedSeconds;
    private string stage;
    private int solvedMask;
    private byte[] pendingCommand;
    private long pendingSequence;
    private int commandAttempts;
    private float nextCommandAt;

    public bool IsConnected => udp != null && Time.unscaledTime - lastStateAt < HelloInterval;
    public bool IsCommandPending => pendingCommand != null;
    public bool CanStartRound => CanResetRound && (stage == "IDLE" || stage == "OVER");
    public bool CanResetRound => IsConnected && !IsCommandPending;
    public bool RequiresPhysicalResetConfirmation => (solvedMask & SyncSolvedBit) != 0;

    private void OnEnable()
    {
        countdownText = GetComponent<TextMeshPro>();
        countdownText.text = "--:--";
        displayedSeconds = -1;
        nextHelloAt = Time.unscaledTime;
        lastStateAt = float.NegativeInfinity;
        stage = null;
        solvedMask = 0;
        pendingCommand = null;
        reportedSocketErrors.Clear();

        if (!IPAddress.TryParse(serverAddress, out IPAddress address) ||
            address.AddressFamily != AddressFamily.InterNetwork)
        {
            Debug.LogError("Server Countdown needs an IPv4 address.", this);
            enabled = false;
            return;
        }

        try
        {
            udp = new UdpClient(ClientPort);
            serverEndPoint = new IPEndPoint(address, ServerPort);
            udp.Client.Blocking = false;
        }
        catch (SocketException exception)
        {
            Debug.LogError($"Could not open countdown UDP port {ClientPort}: {exception.Message}", this);
            enabled = false;
        }
    }

    private void Update()
    {
        float now = Time.unscaledTime;
        try
        {
            ReceiveMessages(now);
        }
        catch (SocketException exception)
        {
            ReportSocketError(exception);
        }

        if (now - lastStateAt >= HelloInterval && now >= nextHelloAt)
        {
            nextHelloAt = now + HelloInterval;
            Send(Hello);
        }

        UpdatePendingCommand(now);
    }

    public bool TryStartRound(bool physicalResetConfirmed = false)
    {
        return CanStartRound && TryQueueCommand("START", physicalResetConfirmed);
    }

    public bool TryResetRound(bool physicalResetConfirmed = false)
    {
        return CanResetRound && TryQueueCommand("RESET", physicalResetConfirmed);
    }

    private bool TryQueueCommand(string command, bool physicalResetConfirmed)
    {
        if (RequiresPhysicalResetConfirmation && !physicalResetConfirmed)
            return false;

        pendingSequence = nextSequence++;
        pendingCommand = Encoding.ASCII.GetBytes(FormattableString.Invariant($"{command},{pendingSequence}\n"));
        commandAttempts = 0;
        nextCommandAt = Time.unscaledTime;
        return true;
    }

    private void UpdatePendingCommand(float now)
    {
        if (pendingCommand == null || now < nextCommandAt)
            return;

        if (commandAttempts >= MaxCommandAttempts)
        {
            Debug.LogWarning($"Round command {pendingSequence} timed out waiting for ACK.", this);
            pendingCommand = null;
            return;
        }

        commandAttempts++;
        nextCommandAt = now + CommandRetryInterval;
        Send(pendingCommand);
    }

    private void Send(byte[] datagram)
    {
        try
        {
            udp.Send(datagram, datagram.Length, serverEndPoint);
        }
        catch (SocketException exception)
        {
            ReportSocketError(exception);
        }
    }

    private void ReportSocketError(SocketException exception)
    {
        if (exception.SocketErrorCode != SocketError.WouldBlock &&
            reportedSocketErrors.Add(exception.SocketErrorCode))
            Debug.LogWarning($"Countdown UDP: {exception.SocketErrorCode}. Will retry.", this);
    }

    private void ReceiveMessages(float now)
    {
        var sender = new IPEndPoint(IPAddress.Any, 0);
        for (int packet = 0; packet < MaxPacketsPerFrame && udp.Client.Poll(0, SelectMode.SelectRead); packet++)
        {
            byte[] datagram = udp.Receive(ref sender);
            if (sender.Port != ServerPort)
                continue;

            foreach (string rawLine in Encoding.ASCII.GetString(datagram).Split('\n'))
                HandleMessage(rawLine.TrimEnd('\r'), now);
        }
    }

    private void HandleMessage(string line, float now)
    {
        if (line.StartsWith("ACK,", StringComparison.Ordinal))
        {
            // ACK stops retransmission. STATE describes whether the round changed.
            if (pendingCommand != null &&
                long.TryParse(line.Substring(4), NumberStyles.None, CultureInfo.InvariantCulture, out long sequence) &&
                sequence == pendingSequence)
                pendingCommand = null;
            return;
        }

        if (line.StartsWith("STATE,", StringComparison.Ordinal))
            ApplyState(line, now);
    }

    private void ApplyState(string line, float now)
    {
        string[] fields = line.Split(',');
        if (fields.Length != 7 ||
            !int.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out int seconds) ||
            !int.TryParse(fields[3], NumberStyles.None, CultureInfo.InvariantCulture, out int mask))
            return;

        lastStateAt = now;
        stage = fields[4];
        solvedMask = mask;
        reportedSocketErrors.Clear();
        if (seconds == displayedSeconds)
            return;

        displayedSeconds = seconds;
        countdownText.text = $"{seconds / 60:00}:{seconds % 60:00}";
    }

    private void OnDisable()
    {
        udp?.Dispose();
        udp = null;
        pendingCommand = null;
    }
}
