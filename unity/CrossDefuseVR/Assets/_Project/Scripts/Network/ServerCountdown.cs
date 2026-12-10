using System;
using System.Collections.Generic;
using System.Globalization;
using System.Net;
using System.Net.Sockets;
using System.Text;
using TMPro;
using UnityEngine;

// 接收樹莓派的 UDP 訊息，更新場景倒數和平台位置，並送出開局與重設指令。
// [RequireComponent(...)] 是 Unity 的 attribute。把這支腳本掛到物件時，Unity 會確保同一個物件上有 TextMeshPro。
// typeof(TextMeshPro) 取得元件的型別，交給 attribute 當參數。
[RequireComponent(typeof(TextMeshPro))]
public sealed class ServerCountdown : MonoBehaviour
{
    // 樹莓派接收 UDP 指令的連接埠，也是 Unity 檢查的回覆來源埠。
    private const int ServerPort = 5005;
    // Unity 本機接收 UDP 封包的連接埠。
    private const int ClientPort = 5006;
    // 每次 Update 最多讀取的封包數量。
    private const int MaxPacketsPerFrame = 32;
    // 判定 STATE 逾時的秒數，也是兩次 HELLO 之間的最短間隔。
    private const float HelloInterval = 1f;
    // 同一筆指令兩次傳送之間的秒數。
    private const float CommandRetryInterval = 0.2f;
    private const float LeverRefreshInterval = 0.2f;
    private const int MaxCommandAttempts = 4; // 首次送出加上最多三次重送。
    // 出口拉桿拉到 90% 以上就算拉下。四次都沒收到 ACK 時，隔 1 秒換新序號再送。
    private const int UnlockPullThreshold = 90;
    private const float UnlockRetryInterval = 1f;
    // STATE 的 solved_mask 用各個位元記錄解題結果。從 0 開始算的第 2 個位元（值為 4）代表同步鎖。
    // 1 << 2 把二進位的 0001 左移兩格，得到 0100，也就是十進位的 4。
    private const int SyncSolvedBit = 1 << 2;
    // 預先轉成 ASCII 位元組的握手訊息，內容是 HELLO 加一個換行。
    private static readonly byte[] Hello = Encoding.ASCII.GetBytes("HELLO\n");
    // 存放下一筆新指令可用的序號，初始值是 Unix 毫秒。重送沿用原序號，以便伺服器辨識。
    private static long nextSequence = DateTimeOffset.UtcNow.ToUnixTimeMilliseconds();

    // 在 Inspector 填入樹莓派的 IPv4。127.0.0.1 供同一台電腦上的伺服器測試。
    // [SerializeField] 讓 Unity 儲存這個 private 欄位，並在 Inspector 裡顯示它。
    [SerializeField] private string serverAddress = "127.0.0.1";
    // Android APK 直接走 Wi-Fi，使用聯測熱點上的樹莓派位址。
    [SerializeField] private string questServerAddress = "172.20.10.14";
    // 存放場景中平台的 Transform 參考，可透過它讀取和修改平台位置。
    [SerializeField] private Transform movingPlatform;
    // Moving Platform 上的載人元件。沒有掛載時沿用原本的桌面平台移動。
    private PlatformRider platformRider;
    // 在 Inspector 指定 MapRoot 上的 MapGrid 元件，讓收到的地圖能交給它繪製。
    [SerializeField] private MapGrid mapGrid;
    // 存放目前物件上的 TextMeshPro 元件，用來設定畫面上的倒數文字。
    private TextMeshPro countdownText;
    // 存放 Unity 的 UDP 收送物件。停用元件並關閉連接埠後設為 null。
    private UdpClient udp;
    // 存放傳送目的地，由樹莓派的 IPv4 和 ServerPort 組成。
    private IPEndPoint serverEndPoint;
    // 存放已寫進 Console 的 socket 錯誤代碼，避免同一種錯誤一直刷訊息。
    private readonly HashSet<SocketError> reportedSocketErrors = new HashSet<SocketError>();
    // 最早能再送 HELLO 的 Unity 時間點，單位是秒。
    private float nextHelloAt;
    // 最近一次收到有效 STATE 的 Unity 時間點，單位是秒。啟用時用負無限表示還沒收到。
    private float lastStateAt;
    // 上次寫進倒數文字的剩餘秒數。初始值 -1 表示畫面還在顯示 --:--。
    private int displayedSeconds;
    // 上一則有效 STATE 傳來的遊戲階段，例如 IDLE 或 EXPLORE。
    private string stage;
    // 上一則有效 STATE 傳來的完整已解模組整數，例如 5 代表 BUTTON 和 SYNC 已解開。
    private int solvedMask;
    // 記住本局實際收到的開局封包。STATE 能補座標，POS 本身遺失時仍會請伺服器補送。
    private bool hasModules;
    private bool hasMapPacket;
    private bool hasPositionPacket;
    private bool hasActiveRound => stage != null && stage != "IDLE" && stage != "OVER";
    // 等待確認的完整 UDP 封包，例如 START,123 加換行。沒有待確認指令時是 null。
    private byte[] pendingCommand;
    // 這筆待確認指令的序號，用來比對收到的 ACK。
    private long pendingSequence;
    // 這筆指令已嘗試傳送幾次，包含第一次。
    private int commandAttempts;
    // 最早可傳送或重送這筆指令的 Unity 時間點，單位是秒。
    private float nextCommandAt;

    // 上次送出的拉桿值（0～100），以及下一次定期重送的時間點。
    private int lastSentLeverPosition;
    private float nextLeverAt;
    // 最早可以再排入一筆 SOLVED,UNLOCK 的時間點，單位是秒。
    private float nextUnlockAt;

    // Stage 來自 STATE。旋鈕目標是 1～8 格，POT 回傳的目前值則是 0～100。
    public string Stage => stage;
    public int? PotTarget { get; private set; }
    public int? PotPosition { get; private set; }
    public int LeverPosition { get; private set; }
    // 樹莓派透過 STATE 提供的本局失誤次數。
    public int StrikeCount { get; private set; }
    // STATE 的已解除模組位元（PROTOCOL 4.3），給音效判斷「剛解開一個模組」。
    public int SolvedMask => solvedMask;
    // 倒數目前顯示的剩餘秒數；還沒收到 STATE 或斷線時是 -1。OVER 時伺服器停在結束那一刻的秒數。
    public int SecondsLeft => displayedSeconds;
    // GAME_OVER 提供勝負與原因。尚未收到結果時，原因為 null。
    public bool RoundWon { get; private set; }
    public string RoundEndReason { get; private set; }
    public string RoundResult => RoundEndReason == null
        ? null
        : RoundWon ? "Round won" : $"Round lost ({RoundEndReason})";
    public bool CanMoveLever => IsConnected && stage == "SYNC";
    // 出口拉桿往玩家拉下的程度（0～100）。只在 UNLOCK 使用，不會當成 LEVER 送出。
    public int UnlockPull { get; private set; }
    public bool IsUnlockLeverPulled => UnlockPull >= UnlockPullThreshold;
    // 拉下之後就固定在底部，不能再拉。
    public bool CanPullUnlockLever => IsConnected && stage == "UNLOCK" && !IsUnlockLeverPulled;

    // 用最近一次有效 STATE 的時間判斷連線，因為 UDP 本身沒有持續連線的狀態。
    // 這裡的 => 是屬性 getter 的簡寫，讀取屬性時才計算右邊的結果。
    // && 由左往右判斷，左邊為 false 時就不算右邊。
    //UDP 收發物件存在，而且上次收到 STATE 距今不到一秒，就視為已連線。
    public bool IsConnected => udp != null && Time.unscaledTime - lastStateAt < HelloInterval;
    public bool IsCommandPending => pendingCommand != null;
    // 已連線且沒有指令在等 ACK 時，可以重設。只有待機或上一局結束時才可開局。
    // && 要兩邊都成立，|| 只要其中一邊成立。!IsCommandPending 表示目前沒有待確認的指令。
    public bool CanStartRound => CanResetRound && (stage == "IDLE" || stage == "OVER");
    public bool CanResetRound => IsConnected && !IsCommandPending;
    // 如果同步鎖已解開，開局或重設前要先確認實體裝置已復位。
    // & 對整數逐位做 AND，只保留雙方都是 1 的位元。
    // 例如 solvedMask = 5（0101），0101 & 0100 得到 0100，!= 0 就是 true。
    // 若 solvedMask = 1（0001），0001 & 0100 得到 0000，結果就是 false。
    public bool RequiresPhysicalResetConfirmation => (solvedMask & SyncSolvedBit) != 0;

    private void OnEnable()
    {
        // 元件啟用時先顯示 --:--，第一次收到有效 STATE 才顯示伺服器的秒數。
        countdownText = GetComponent<TextMeshPro>();
        countdownText.text = "--:--";
        displayedSeconds = -1;
        // 讓下一幀可立即送出 HELLO，並清除上次啟用時留下的連線與遊戲狀態。
        nextHelloAt = Time.unscaledTime;
        lastStateAt = float.NegativeInfinity;
        stage = null;
        solvedMask = 0;
        StrikeCount = 0;
        pendingCommand = null;
        PotTarget = null;
        PotPosition = null;
        LeverPosition = 0;
        UnlockPull = 0;
        RoundWon = false;
        RoundEndReason = null;
        reportedSocketErrors.Clear();
        platformRider = movingPlatform != null ? movingPlatform.GetComponent<PlatformRider>() : null;
        if (platformRider != null)
            platformRider.ResetRound();
        ClearRoundSetup();

        // TryParse 回傳是否轉換成功，out 把轉換後的 IP 存到 address。
        // 前面的 ! 反轉結果。解析失敗時，|| 會直接成立，右側就不會讀取 address.AddressFamily。
        string configuredAddress = Application.platform == RuntimePlatform.Android ? questServerAddress : serverAddress;
        if (!IPAddress.TryParse(configuredAddress, out IPAddress address) ||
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
            // 使用非阻塞 socket，避免等封包時卡住 Unity 的主執行緒。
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
        // 用不受 Time.timeScale 影響的時間處理連線逾時與重送。
        // 這一幀的 Unity 時間點，單位是秒。後續收訊和重送都共用這個值。
        float now = Time.unscaledTime;
        try
        {
            ReceiveMessages(now);
        }
        catch (SocketException exception)
        {
            ReportSocketError(exception);
        }

        // 超過一秒沒收到 STATE 就算斷線，倒數改回 --:--，不要停在最後收到的秒數讓人以為還在跑。
        // 重新收到 STATE 時 displayedSeconds 是 -1，一定跟伺服器秒數不同，倒數會馬上寫回來。
        if (!IsConnected && displayedSeconds != -1)
        {
            displayedSeconds = -1;
            countdownText.text = "--:--";
        }

        if (ShouldSendHello(now))
        {
            nextHelloAt = now + HelloInterval;
            Send(Hello);
        }

        // 先排入拉下拉桿的事件，同一幀就能送出第一次。
        UpdateUnlock(now);
        UpdatePendingCommand(now);
        UpdateLever(now);
    }

    private bool ShouldSendHello(float now)
    {
        // STATE 進入遊戲後就開始檢查四包，不依賴可能遺失的 GAME_START。
        bool missingSetup = hasActiveRound &&
                            (!hasModules || !PotTarget.HasValue || !hasMapPacket || !hasPositionPacket);
        bool missingResult = stage == "OVER" && RoundEndReason == null;
        return now >= nextHelloAt && (now - lastStateAt >= HelloInterval || missingSetup || missingResult);
    }

    public void SetLeverPosition(int position)
    {
        // Slider 傳入玩家選的值，Update 負責依通訊頻率送出。
        LeverPosition = Mathf.Clamp(position, 0, 100);
    }

    private void UpdateLever(float now)
    {
        // 進入 SYNC 時立即送。變化超過 2 時提前送，停在原位也每 200 ms 補送一次。
        // LEVER 是即時位置，不會放進等待 ACK 的 START／RESET 佇列。
        if (!CanMoveLever || (now < nextLeverAt && Mathf.Abs(LeverPosition - lastSentLeverPosition) <= 2))
            return;

        lastSentLeverPosition = LeverPosition;
        nextLeverAt = now + LeverRefreshInterval;
        Send(Encoding.ASCII.GetBytes(FormattableString.Invariant($"LEVER,{LeverPosition}\n")));
    }

    // VR 的出口拉桿和電腦畫面的 Pull exit lever 都呼叫這裡。拉到門檻就固定在底部（100）。
    public void SetUnlockPull(int position)
    {
        if (stage != "UNLOCK" || IsUnlockLeverPulled)
            return;

        UnlockPull = Mathf.Clamp(position, 0, 100);
        if (IsUnlockLeverPulled)
            UnlockPull = 100;
    }

    private void UpdateUnlock(float now)
    {
        // 拉下出口拉桿後送 SOLVED,<seq>,UNLOCK，跟 START／RESET 一樣等 ACK、每 200 ms 重送。
        // 已有指令在等 ACK（例如剛按了 Reset）就先等它結束。四次都沒收到 ACK 時，
        // 只要 STATE 還是 UNLOCK，隔 1 秒換新序號再送。樹莓派只在 UNLOCK 算這個事件，
        // 進入 FINAL 之後才到的重送只會回 ACK，不會重複處理。
        if (stage != "UNLOCK" || !IsUnlockLeverPulled || !IsConnected || IsCommandPending || now < nextUnlockAt)
            return;

        QueueReliableCommand("SOLVED", "UNLOCK");
        nextUnlockAt = now + UnlockRetryInterval;
    }

    // 由介面呼叫。回傳 true 表示指令已排隊，伺服器的遊戲階段由之後收到的 STATE 更新。
    // physicalResetConfirmed 表示操作者是否已確認實體裝置復位，預設為 false。
    public bool TryStartRound(bool physicalResetConfirmed = false)
    {
        return CanStartRound && TryQueueCommand("START", physicalResetConfirmed);
    }

    // physicalResetConfirmed 沿用開局的定義，表示是否已確認實體裝置復位。
    public bool TryResetRound(bool physicalResetConfirmed = false)
    {
        return CanResetRound && TryQueueCommand("RESET", physicalResetConfirmed);
    }

    public bool TryReportTrapHit()
    {
        // 只有探索階段能回報陷阱碰撞。已有一筆在等 ACK 時，保留原來的指令。
        if (!IsConnected || IsCommandPending || stage != "EXPLORE")
            return false;

        QueueReliableCommand("FAIL", "TRAP");
        return true;
    }

    // command 存放指令名稱 START 或 RESET，稍後會加上序號組成封包。
    private bool TryQueueCommand(string command, bool physicalResetConfirmed)
    {
        if (RequiresPhysicalResetConfirmation && !physicalResetConfirmed)
            return false;

        // OVER 補回結果時也會收到上一局地圖。送出新一局的 START 前先清掉這批資料。
        if (command == "START")
            ClearRoundSetup();

        QueueReliableCommand(command);
        return true;
    }

    private void QueueReliableCommand(string command, string argument = null)
    {
        // START 和 RESET 只帶序號，事件多一段名稱，例如 FAIL,123,TRAP、SOLVED,124,UNLOCK。
        // 後置 ++ 先把目前的 nextSequence 指派給 pendingSequence，再把 nextSequence 加一。
        // $ 開頭的字串會把大括號內的值填進字串，Invariant 讓組出的封包使用固定文化設定。
        pendingSequence = nextSequence++;
        string suffix = argument == null ? string.Empty : "," + argument;
        pendingCommand = Encoding.ASCII.GetBytes(FormattableString.Invariant($"{command},{pendingSequence}{suffix}\n"));
        commandAttempts = 0;
        nextCommandAt = Time.unscaledTime;
    }

    private void UpdatePendingCommand(float now)
    {
        if (pendingCommand == null || now < nextCommandAt)
            return;

        // 送完最後一次後仍保留等待 ACK 的時間，逾時才清除指令，讓玩家可以再操作。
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

    // datagram 是要送出的原始封包位元組，例如預先編好的 HELLO 或待確認的指令。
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

    // exception 存放收送失敗時拋出的例外。這裡只取它的 SocketErrorCode。
    private void ReportSocketError(SocketException exception)
    {
        // 略過暫時讀寫不到的 WouldBlock。其他錯誤每種只記一次，收到有效 STATE 後重新計算。
        if (exception.SocketErrorCode != SocketError.WouldBlock &&
            reportedSocketErrors.Add(exception.SocketErrorCode))
            Debug.LogWarning($"Countdown UDP: {exception.SocketErrorCode}. Will retry.", this);
    }

    private void ReceiveMessages(float now)
    {
        // Poll 先確認 socket 可讀才接收。只處理來源 port 為 5005 的封包。
        // sender 初始是任意位址與埠，Receive 透過 ref 把它改成這個封包的來源位址與埠。
        var sender = new IPEndPoint(IPAddress.Any, 0);
        // packet 是這一幀讀取封包的迴圈索引，從 0 開始。
        for (int packet = 0; packet < MaxPacketsPerFrame && udp.Client.Poll(0, SelectMode.SelectRead); packet++)
        {
            // datagram 存放這次收到的原始封包位元組，解碼後才會變成文字。
            byte[] datagram = udp.Receive(ref sender);
            if (sender.Port != ServerPort)
                continue;

            // 一個封包可以包含多行。以換行切開，再去掉 Windows 換行可能留下的 CR。
            // rawLine 存放切出來的其中一行，尾端可能還有 CR。
            foreach (string rawLine in Encoding.ASCII.GetString(datagram).Split('\n'))
                HandleMessage(rawLine.TrimEnd('\r'), now);
        }
    }

    // line 是去掉行尾 CR 的單行訊息，例如 POS,3,5。now 是本幀接收的時間點。
    private void HandleMessage(string line, float now)
    {
        if (line.StartsWith("ACK,", StringComparison.Ordinal))
        {
            // 只有序號相符的 ACK 才會停止重送。開局或重設結果看之後收到的 STATE。
            // Substring(4) 從索引 4 取到字串末尾，跳過前四個字元 ACK,。
            // 例如 ACK,123 會取出 123。TryParse 成功後，才拿 sequence 跟等待中的序號比較。
            if (pendingCommand != null &&
                long.TryParse(line.Substring(4), NumberStyles.None, CultureInfo.InvariantCulture, out long sequence) &&
                sequence == pendingSequence)
                pendingCommand = null;
            return;
        }
        if (line.StartsWith("POS,", StringComparison.Ordinal))
        {
            // POS,x,y 必須剛好有三段，而且 x、y 都是 0～7 的整數，才對應到 8×8 地圖上的格子。
            // 以 POS,3,5 為例，fields[0] 是 POS，fields[1] 是欄字串 3，fields[2] 是列字串 5。
            string[] fields = line.Split(',');
            // && 會先確定有三段，才存取 fields[1] 和 fields[2]，避免陣列越界。
            // TryParse 成功後，x 存地圖欄號，y 存地圖列號，接著才檢查範圍。
            if (fields.Length == 3 && TryParseCell(fields[1], fields[2], out int x, out int y))
            {
                hasPositionPacket = true;
                // 開局的 POS 可能比 EXPLORE 的 STATE 先到。載人版用第一個有效的遊戲 STATE 出生，
                // 避免在這之前用到待機座標。之後 POS 可直接觸發平台移動。
                if (hasActiveRound)
                    MovePlatformTo(x, y);
            }

            return;
        }
        if (line.StartsWith("MAP,", StringComparison.Ordinal))
        {
            // MAP,8,8,<格子字串> 共四段。width 和 height 存伺服器傳來的欄數和列數。
            string[] fields = line.Split(',');
            if (fields.Length == 4 &&
                int.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out int width) &&
                int.TryParse(fields[2], NumberStyles.None, CultureInfo.InvariantCulture, out int height) &&
                width == MapGrid.Size && height == MapGrid.Size && fields[3].Length == width * height)
            {
                hasMapPacket = true;
                if (mapGrid != null)
                    mapGrid.ShowMap(fields[3], hasActiveRound);
            }

            return;
        }

        if (line.StartsWith("MODULES,", StringComparison.Ordinal))
        {
            // 低四個位元代表協定定義的四個模組。
            if (int.TryParse(line.Substring(8), NumberStyles.None, CultureInfo.InvariantCulture, out int mask) &&
                mask <= 15)
                hasModules = true;
            return;
        }

        if (line.StartsWith("CFG,SYNC,", StringComparison.Ordinal))
        {
            // CFG,SYNC,3,6 的第一個數字是 VR 玩家要讀給實體玩家的旋鈕目標。
            string[] fields = line.Split(',');
            if (fields.Length == 4 &&
                int.TryParse(fields[2], NumberStyles.None, CultureInfo.InvariantCulture, out int target) &&
                int.TryParse(fields[3], NumberStyles.None, CultureInfo.InvariantCulture, out int leverTarget) &&
                target >= 1 && target <= 8 && leverTarget >= 1 && leverTarget <= 8 && target != leverTarget)
                PotTarget = target;
            return;
        }

        if (line.StartsWith("POT,", StringComparison.Ordinal))
        {
            // 例如 POT,33 表示實體旋鈕目前約在第 3 格。這裡先保留原始的 0～100。
            if (int.TryParse(line.Substring(4), NumberStyles.None, CultureInfo.InvariantCulture, out int position) &&
                position >= 0 && position <= 100)
                PotPosition = position;
            return;
        }

        if (line.StartsWith("GAME_OVER,", StringComparison.Ordinal))
        {
            // 例如 GAME_OVER,WIN,DEFUSED 或 GAME_OVER,LOSE,WIRE。
            string[] fields = line.Split(',');
            if (fields.Length == 3 && fields[2].Length > 0 && (fields[1] == "WIN" || fields[1] == "LOSE"))
            {
                RoundWon = fields[1] == "WIN";
                RoundEndReason = fields[2];
            }
            return;
        }

        if (line.StartsWith("STATE,", StringComparison.Ordinal))
            ApplyState(line, now);
    }

    private void ApplyState(string line, float now)
    {
        // STATE 共有七段。這裡讀取剩餘秒數、已解模組的位元遮罩，以及目前的遊戲階段。
        // fields[1] 是秒數、fields[2] 是失誤次數、fields[3] 是已解遮罩，fields[4] 是階段。
        string[] fields = line.Split(',');
        // 任何一項檢查失敗就直接 return。|| 會先檢查長度，長度不符時就不取欄位。
        if (fields.Length != 7 ||
            !int.TryParse(fields[1], NumberStyles.None, CultureInfo.InvariantCulture, out int seconds) ||
            !int.TryParse(fields[2], NumberStyles.None, CultureInfo.InvariantCulture, out int strikes) ||
            !int.TryParse(fields[3], NumberStyles.None, CultureInfo.InvariantCulture, out int mask))
            return;

        // 每次收到有效 STATE 都更新心跳和遊戲狀態。只有秒數改變時才重寫倒數文字。
        lastStateAt = now;
        ApplyStage(fields[4]);
        solvedMask = mask;
        StrikeCount = strikes;
        // 遊戲中的 STATE 也帶平台座標，開局時可定位玩家，之後可補回漏掉的 POS。
        if (hasActiveRound && TryParseCell(fields[5], fields[6], out int x, out int y))
            MovePlatformTo(x, y);

        reportedSocketErrors.Clear();
        if (seconds == displayedSeconds)
            return;

        displayedSeconds = seconds;
        // 整除 60 得到分鐘，除以 60 的餘數是秒數。兩個數字都補成至少兩位。
        // 冒號後面的 00 是數字格式。例如秒數是 287，287 / 60 = 4、287 % 60 = 47，組成 04:47。
        countdownText.text = $"{seconds / 60:00}:{seconds % 60:00}";
    }

    private void ApplyStage(string nextStage)
    {
        if (stage == nextStage)
            return;

        // 回到待機或開啟下一局後，清掉上一局的結果。
        if (nextStage == "IDLE" || (stage == "OVER" && nextStage != "OVER"))
        {
            RoundWon = false;
            RoundEndReason = null;
            if (platformRider != null)
                platformRider.ResetRound();
        }

        // 從一局（或結果畫面）回到待機時，平台和玩家回到起點。剛啟動時本來就在起點，不用移。
        // OVER 不移，讓玩家留在原地看結果牌；從 OVER 直接再玩一局時，開局的 STATE 會把玩家放到新起點。
        if (nextStage == "IDLE" && stage != null && platformRider != null)
            platformRider.ReturnHome();

        if (nextStage == "IDLE" || nextStage == "OVER")
        {
            ClearRoundSetup();
            PotPosition = null;
            LeverPosition = 0;
            UnlockPull = 0;
        }

        if (nextStage == "SYNC")
            nextLeverAt = float.NegativeInfinity;

        // 進入 UNLOCK 時出口拉桿回到直立，等玩家拉下。
        if (nextStage == "UNLOCK")
        {
            UnlockPull = 0;
            nextUnlockAt = float.NegativeInfinity;
        }

        stage = nextStage;
        if (hasActiveRound && mapGrid != null)
            mapGrid.ShowCurrentMap();
    }

    private void ClearRoundSetup()
    {
        hasModules = false;
        hasMapPacket = false;
        hasPositionPacket = false;
        PotTarget = null;
        if (mapGrid != null)
            mapGrid.ForgetMap();
    }

    private static bool TryParseCell(string column, string row, out int x, out int y)
    {
        y = 0;
        return int.TryParse(column, NumberStyles.None, CultureInfo.InvariantCulture, out x) &&
               int.TryParse(row, NumberStyles.None, CultureInfo.InvariantCulture, out y) &&
               x < MapGrid.Size && y < MapGrid.Size;
    }

    private void MovePlatformTo(int x, int y)
    {
        if (movingPlatform == null)
            return;

        // 地圖的欄、列對應 Unity 的 X、Z。Y 保留平台原本的高度。
        Vector3 position = MapGrid.CellLocalPosition(x, y, movingPlatform.localPosition.y);
        if (platformRider != null)
            platformRider.SetTarget(position);
        else
            movingPlatform.localPosition = position;
    }

    private void OnDisable()
    {
        // 離開 Play 模式或停用元件時釋放 UDP port，並清掉尚未確認的指令。
        // ?. 只在 udp 有物件時才呼叫 Dispose()。如果 udp 是 null，這行會跳過。
        udp?.Dispose();
        udp = null;
        pendingCommand = null;
    }
}
