using System;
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
            udp.Connect(address, ServerPort);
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
            if (now - lastStateAt >= RetryInterval && now >= nextHelloAt)
            {
                nextHelloAt = now + RetryInterval;
                udp.Send(Hello, Hello.Length);
            }
        }
        catch (SocketException exception) when (
            exception.SocketErrorCode == SocketError.WouldBlock ||
            exception.SocketErrorCode == SocketError.ConnectionReset ||
            exception.SocketErrorCode == SocketError.ConnectionRefused)
        {
            // A local server may start after Unity or be restarted during a test.
        }
        catch (SocketException exception)
        {
            Debug.LogError($"Countdown UDP stopped: {exception.Message}", this);
            enabled = false;
        }
    }

    private void ReceiveStates(float now)
    {
        var sender = new IPEndPoint(IPAddress.Any, 0);
        for (int packet = 0; packet < MaxPacketsPerFrame && udp.Client.Poll(0, SelectMode.SelectRead); packet++)
        {
            byte[] datagram = udp.Receive(ref sender);
            foreach (string line in Encoding.ASCII.GetString(datagram).Split('\n'))
            {
                if (!line.StartsWith("STATE,", StringComparison.Ordinal))
                    continue;

                string[] fields = line.Split(',');
                if (fields.Length != 7 ||
                    !int.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out int seconds))
                    continue;

                lastStateAt = now;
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
