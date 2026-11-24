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
    private const float RetryInterval = 1f;
    private static readonly byte[] Hello = Encoding.ASCII.GetBytes("HELLO\n");

    [SerializeField] private string serverAddress = "127.0.0.1";

    private TextMeshPro countdownText;
    private UdpClient udp;
    private IPEndPoint serverEndPoint;
    private readonly HashSet<SocketError> reportedSocketErrors = new HashSet<SocketError>();
    private float nextHelloAt;
    private float lastStateAt;
    private int displayedSeconds;

    private void OnEnable()
    {
        countdownText = GetComponent<TextMeshPro>();
        countdownText.text = "--:--";
        displayedSeconds = -1;
        nextHelloAt = Time.unscaledTime;
        lastStateAt = float.NegativeInfinity;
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
            ReceiveStates(now);
        }
        catch (SocketException exception)
        {
            ReportSocketError(exception);
        }

        if (now - lastStateAt < RetryInterval || now < nextHelloAt)
            return;

        nextHelloAt = now + RetryInterval;
        try
        {
            udp.Send(Hello, Hello.Length, serverEndPoint);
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

    private void ReceiveStates(float now)
    {
        var sender = new IPEndPoint(IPAddress.Any, 0);
        for (int packet = 0; packet < MaxPacketsPerFrame && udp.Client.Poll(0, SelectMode.SelectRead); packet++)
        {
            byte[] datagram = udp.Receive(ref sender);
            if (sender.Port != ServerPort)
                continue;

            foreach (string rawLine in Encoding.ASCII.GetString(datagram).Split('\n'))
            {
                string line = rawLine.TrimEnd('\r');
                if (!line.StartsWith("STATE,", StringComparison.Ordinal))
                    continue;

                string[] fields = line.Split(',');
                if (fields.Length != 7 ||
                    !int.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out int seconds))
                    continue;

                lastStateAt = now;
                reportedSocketErrors.Clear();
                if (seconds == displayedSeconds)
                    continue;

                displayedSeconds = seconds;
                countdownText.text = $"{seconds / 60:00}:{seconds % 60:00}";
            }
        }
    }

    private void OnDisable()
    {
        udp?.Dispose();
        udp = null;
    }
}
