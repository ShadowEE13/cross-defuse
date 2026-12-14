using System.Collections;
using UnityEngine;
using UnityEngine.XR.Interaction.Toolkit.Inputs.Haptics;

// 美術包 ②：VR 端的音效和手把震動。進入 Main 場景後自動掛到 CountdownText（有 ServerCountdown 的物件），
// 不用改場景。只讀 ServerCountdown 的狀態變化，不送任何封包，也不改遊戲規則。
// 音效在 Resources/Audio，由 unity/tools/generate_audio.py 產生。
// 跟實體蜂鳴器的分工：倒數滴答、同步鎖對準的嗶聲只留給蜂鳴器；失誤、爆炸、成功兩邊都有，VR 這邊是戴頭盔聽的版本。
[RequireComponent(typeof(ServerCountdown))]
public sealed class GameFeedback : MonoBehaviour
{
    // 各音效的音量（0～1）。12/11 上午只調這裡的數字。
    private const float StrikeVolume = 0.8f;
    private const float SolvedVolume = 0.7f;
    private const float DoorVolume = 0.7f;
    private const float LeverVolume = 0.8f;
    private const float CageVolume = 0.8f;
    private const float ExplosionVolume = 1f;
    private const float DefusedVolume = 0.8f;
    private const float StartVolume = 0.55f;
    private const float ArriveVolume = 0.6f;
    private const float ClickVolume = 0.5f;
    private const float MoveVolume = 0.35f;
    // 環境嗡聲：待機時小聲、遊戲中大一點，切換時用 DroneFadeSeconds 慢慢變。
    private const float DroneIdleVolume = 0.08f;
    private const float DroneRoundVolume = 0.2f;
    private const float DroneFadeSeconds = 1.5f;
    // 最後 HeartbeatSeconds 秒每秒一下心跳，越接近 0 越大聲。
    private const int HeartbeatSeconds = 30;
    private const float HeartbeatMinVolume = 0.3f;
    private const float HeartbeatMaxVolume = 0.75f;

    private static GameFeedback instance;

    private ServerCountdown server;
    private PlatformRider platform;
    private HapticImpulsePlayer[] haptics = new HapticImpulsePlayer[0];
    private AudioSource effects;
    private AudioSource drone;
    private AudioSource move;
    private AudioClip strike, solved, door, lever, explosion, defused, roundStart, arrive, click, heartbeat, cageUnlock;

    // 上一幀看到的狀態。haveBaseline 是 false（剛啟動、斷線後重新連上）時只記下來，不播聲音、不震動，
    // 中途連上時才不會把已經發生的失誤、解開當成新的事件。
    private bool haveBaseline;
    private string lastStage;
    private int lastStrikes;
    private int lastMask;
    private bool lastLeverPulled;
    private bool resultPlayed;
    private int lastHeartbeat = -1;

    [RuntimeInitializeOnLoadMethod(RuntimeInitializeLoadType.AfterSceneLoad)]
    private static void Install()
    {
        var server = FindFirstObjectByType<ServerCountdown>();
        if (server != null && server.GetComponent<GameFeedback>() == null)
            server.gameObject.AddComponent<GameFeedback>();
    }

    // 頭盔面板的 Start／Reset 按鈕呼叫。還沒建立（例如其他場景）時不做事。
    public static void PlayClick()
    {
        if (instance != null)
            instance.Play(instance.click, ClickVolume);
    }

    private void Awake()
    {
        instance = this;
        server = GetComponent<ServerCountdown>();
        strike = Load("strike");
        solved = Load("module_solved");
        door = Load("door_open");
        lever = Load("lever_clunk");
        explosion = Load("explosion");
        defused = Load("defused");
        roundStart = Load("round_start");
        arrive = Load("arrive");
        click = Load("ui_click");
        heartbeat = Load("heartbeat");
        // 密室版：DEFUSE→UNLOCK 房間 2 的籠子打開。
        cageUnlock = Load("cage_unlock");

        // 一般音效和環境音都是 2D（不分方向），平台移動聲掛在平台上（3D，從腳下傳來）。
        effects = CreateSource(gameObject, null, false, 0f);
        drone = CreateSource(gameObject, Load("ambient_drone_loop"), true, 0f);
        drone.volume = 0f;
    }

    private void Start()
    {
        platform = FindFirstObjectByType<PlatformRider>();
        if (platform != null)
        {
            move = CreateSource(platform.gameObject, Load("platform_move_loop"), true, 1f);
            move.volume = 0f;
        }

        // XR Origin 的左右手控制器各有一個 HapticImpulsePlayer（XRI Starter Assets）。
        haptics = FindObjectsByType<HapticImpulsePlayer>(FindObjectsSortMode.None);
        if (drone.clip != null)
            drone.Play();
    }

    private void OnDestroy()
    {
        if (instance == this)
            instance = null;
    }

    private void Update()
    {
        string stage = server.Stage;
        bool inRound = IsRoundStage(stage);
        UpdateLoops(inRound);

        if (!server.IsConnected)
        {
            haveBaseline = false;
            return;
        }

        int strikes = server.StrikeCount;
        int mask = server.SolvedMask;
        bool leverPulled = server.IsUnlockLeverPulled;
        if (!haveBaseline)
        {
            Remember(stage, strikes, mask, leverPulled);
            // 連上時已經是 OVER，就當作結果已經播過。
            resultPlayed = stage == "OVER";
            haveBaseline = true;
            return;
        }

        if (stage != lastStage)
            OnStageChanged(lastStage, stage);
        if (strikes > lastStrikes)
        {
            Play(strike, StrikeVolume);
            Pulse(0.8f, 0.3f);
        }
        // 多出來的位元＝這一幀新解開的模組。
        // 結束（OVER）那一刻改播結果音，不再疊解開的和弦。
        int newlySolved = mask & ~lastMask;
        if (newlySolved != 0 && stage != "OVER")
        {
            Play(solved, SolvedVolume);
            Pulse(0.3f, 0.1f);
        }
        if (leverPulled && !lastLeverPulled && stage == "UNLOCK")
        {
            Play(lever, LeverVolume);
            Pulse(0.5f, 0.15f);
        }
        if (stage == "OVER" && !resultPlayed && server.RoundEndReason != null)
            PlayResult(server.RoundWon);
        if (inRound)
            UpdateHeartbeat(server.SecondsLeft);

        Remember(stage, strikes, mask, leverPulled);
    }

    private void OnStageChanged(string from, string to)
    {
        if (to == "EXPLORE" && from == "IDLE")
            Play(roundStart, StartVolume);
        else if (to == "SYNC")
            Play(arrive, ArriveVolume);
        else if (to == "DEFUSE" && from == "SYNC")
            Play(door, DoorVolume);
        else if (to == "UNLOCK" && from == "DEFUSE")
            Play(cageUnlock, CageVolume);
        else if (to == "IDLE")
            resultPlayed = false;

        if (!IsRoundStage(to))
            lastHeartbeat = -1;
    }

    private void PlayResult(bool won)
    {
        resultPlayed = true;
        if (won)
        {
            Play(defused, DefusedVolume);
            // 密室版：房間 2 後牆滑開，配上開門聲。
            if (EscapeRoom.IsActive)
                Play(door, DoorVolume);
            StartCoroutine(DoublePulse());
        }
        else
        {
            Play(explosion, ExplosionVolume);
            Pulse(1f, 0.8f);
        }
    }

    private IEnumerator DoublePulse()
    {
        Pulse(0.4f, 0.12f);
        yield return new WaitForSecondsRealtime(0.2f);
        Pulse(0.4f, 0.12f);
    }

    private void UpdateHeartbeat(int seconds)
    {
        // SecondsLeft 是 -1 表示還沒收到秒數或斷線。每個新的秒數只跳一下。
        if (seconds <= 0 || seconds > HeartbeatSeconds || seconds == lastHeartbeat)
            return;

        lastHeartbeat = seconds;
        float urgency = 1f - (seconds - 1f) / (HeartbeatSeconds - 1f);
        Play(heartbeat, Mathf.Lerp(HeartbeatMinVolume, HeartbeatMaxVolume, urgency));
    }

    private void UpdateLoops(bool inRound)
    {
        float step = Time.unscaledDeltaTime / DroneFadeSeconds;
        float droneTarget = inRound ? DroneRoundVolume : DroneIdleVolume;
        drone.volume = Mathf.MoveTowards(drone.volume, droneTarget, step * DroneRoundVolume);

        if (move == null || move.clip == null)
            return;

        // 平台移動時淡入、停下時 0.15 秒內淡出。
        float moveTarget = platform.IsMoving ? MoveVolume : 0f;
        move.volume = Mathf.MoveTowards(move.volume, moveTarget, Time.unscaledDeltaTime / 0.15f * MoveVolume);
        if (move.volume > 0f && !move.isPlaying)
            move.Play();
        else if (move.volume <= 0f && move.isPlaying)
            move.Stop();
    }

    private void Remember(string stage, int strikes, int mask, bool leverPulled)
    {
        lastStage = stage;
        lastStrikes = strikes;
        lastMask = mask;
        lastLeverPulled = leverPulled;
    }

    private void Play(AudioClip clip, float volume)
    {
        if (clip != null)
            effects.PlayOneShot(clip, volume);
    }

    // 左右手一起震。amplitude 0～1，duration 秒。只有頭盔版有效果，桌面 Play 沒有控制器時不做事。
    private void Pulse(float amplitude, float duration)
    {
        foreach (HapticImpulsePlayer player in haptics)
        {
            if (player != null && player.isActiveAndEnabled)
                player.SendHapticImpulse(amplitude, duration);
        }
    }

    private static bool IsRoundStage(string stage)
    {
        return stage == "EXPLORE" || stage == "SYNC" || stage == "DEFUSE" || stage == "UNLOCK" || stage == "FINAL";
    }

    private static AudioClip Load(string clipName)
    {
        AudioClip clip = Resources.Load<AudioClip>("Audio/" + clipName);
        if (clip == null)
            Debug.LogWarning($"Missing VR sound Resources/Audio/{clipName}.wav", null);
        return clip;
    }

    private static AudioSource CreateSource(GameObject owner, AudioClip clip, bool loop, float spatialBlend)
    {
        AudioSource source = owner.AddComponent<AudioSource>();
        source.playOnAwake = false;
        source.clip = clip;
        source.loop = loop;
        source.spatialBlend = spatialBlend;
        // 3D 聲音在 1 m 內全音量、6 m 外聽不到，平台聲只有站在上面的人聽得清楚。
        source.rolloffMode = AudioRolloffMode.Linear;
        source.minDistance = 1f;
        source.maxDistance = 6f;
        source.dopplerLevel = 0f;
        return source;
    }
}
