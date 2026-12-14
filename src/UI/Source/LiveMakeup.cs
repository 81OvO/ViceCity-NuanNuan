#if !STUDIO_PROTECTION_ONLY
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using PricillaShape;

internal sealed class LiveMakeupChoice
{
    internal readonly int Number;
    internal readonly uint Hash;
    internal readonly string Name;
    internal readonly string EnglishName;

    private LiveMakeupChoice(int number, uint hash, string name, string englishName)
    {
        Number = number;
        Hash = hash;
        Name = name;
        EnglishName = englishName;
    }

    internal static LiveMakeupChoice[] Load()
    {
        using (Stream resource = typeof(LiveMakeupChoice).Assembly.GetManifestResourceStream("Vodka.LiveMakeupCatalog.tsv")) {
            if (resource == null) throw new InvalidDataException("未找到原生套妆目录。");
            using (var reader = new StreamReader(resource, Encoding.UTF8)) {
                var choices = new List<LiveMakeupChoice>();
                var hashes = new HashSet<uint>();
                string line;
                while ((line = reader.ReadLine()) != null) {
                    string[] fields = line.Split('\t');
                    int number;
                    uint hash;
                    if (fields.Length != 4 || !int.TryParse(fields[0], NumberStyles.None, CultureInfo.InvariantCulture, out number) ||
                        number != choices.Count + 1 || fields[1].Length != 8 ||
                        !uint.TryParse(fields[1], NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out hash) ||
                        hash == 0 || !hashes.Add(hash) || fields[2].Length == 0)
                        throw new InvalidDataException("原生套妆目录格式有误。");
                    choices.Add(new LiveMakeupChoice(number, hash, fields[2], fields[3]));
                }
                if (choices.Count != 69) throw new InvalidDataException("原生套妆目录不完整。");
                return choices.ToArray();
            }
        }
    }

    public override string ToString()
    {
        return Number.ToString("D2", CultureInfo.InvariantCulture) + "  " + Name +
            (EnglishName.Length == 0 ? "  0x" + Hash.ToString("X8", CultureInfo.InvariantCulture) : "  ·  " + EnglishName);
    }
}

internal enum LiveMakeupOperation { Apply = 1, Restore = 2, Set = 3, Overlay = 4 }

internal enum LiveMakeupResult
{
    Applied = 0,
    Restored = 1,
    AlreadySelected = 2,
    NoRestorePoint = 3,
    NotReady = 4,
    TargetChanged = 5,
    Expired = 6,
    Duplicate = 7,
    Invalid = 8,
    LoadFailed = 9,
    WardrobeChanged = 10,
    Reverted = 11,
    Unconfirmed = 12,
    NativeUnavailable = 13,
    MissingLayer = 14,
    MissingDonor = 15
}

internal sealed class LiveMakeupStatus
{
    internal readonly int Capability;
    internal readonly int Reason;
    internal readonly ulong Session;
    internal readonly ulong Target;
    internal readonly bool CanRestore;
    internal readonly bool HeartbeatFresh;

    internal LiveMakeupStatus(int capability, ulong session, ulong target, bool canRestore, bool heartbeatFresh, int reason = 0)
    {
        Capability = capability;
        Reason = reason;
        Session = session;
        Target = target;
        CanRestore = canRestore;
        HeartbeatFresh = heartbeatFresh;
    }

    // V2 originally reserved byte offset 44 (zero). Only reason 10 can queue
    // while paused, and only if the plugin still publishes a verified target.
    internal bool Ready { get { return Capability == 1 && Session != 0 && Target != 0 && (Reason == 0 || Reason == 10); } }
    internal bool QueueOnly { get { return Ready && (!HeartbeatFresh || Reason == 10); } }

    internal bool SameTarget(LiveMakeupStatus other)
    {
        return other != null && Session == other.Session && Target == other.Target;
    }
}

internal sealed class LiveMakeupConnection : IDisposable
{
    private const string DuplicateGame = "检测到两个同一部署的游戏进程。请只保留一个再试妆。";
    private const int Magic = 0x314D4C56;
    private const int MapSize = 320;
    private const int Version = 2;
    private const int StateOffset = 48;
    private const int Idle = 0;
    private const int Submitted = 1;
    private const int Accepted = 2;
    private const int Completed = 3;
    private const int Canceled = 4;
    private const ulong HeartbeatTimeout = 2500;
    private const ulong PauseWindow = 15000;
    private const ulong RequestLifetime = 15000;
    private const ulong ResponseGracePeriod = 10000;

    private readonly int processId;
    private readonly string expectedGame;
    private readonly GameProcess process;
    private readonly MemoryMappedFile mapping;
    private readonly MemoryMappedViewAccessor view;
    private readonly Mutex writer;
    private Request pending;

    internal bool Waiting { get { return pending != null; } }

    internal static string MapName(int pid)
    {
        return @"Local\VodkaLiveMakeupV2_" + pid.ToString(CultureInfo.InvariantCulture);
    }

    internal static string WriterName(int pid)
    {
        return @"Local\VodkaLiveMakeupV2Writer_" + pid.ToString(CultureInfo.InvariantCulture);
    }

    internal static LiveMakeupConnection Open(string gamePath)
    {
        GameProcess process = GameProcess.FindUnique(gamePath, DuplicateGame);
        MemoryMappedFile map = null;
        try {
            map = MemoryMappedFile.OpenExisting(MapName(process.Id), MemoryMappedFileRights.ReadWrite);
            return new LiveMakeupConnection(process.Id, map, process, gamePath);
        } catch (FileNotFoundException error) {
            process.Dispose();
            throw new IOException("游戏未连接实时换妆组件。", error);
        } catch {
            if (map != null) map.Dispose();
            process.Dispose();
            throw;
        }
    }

    internal LiveMakeupConnection(int processId, MemoryMappedFile mapping, GameProcess process = null, string expectedGame = null)
    {
        this.processId = processId;
        this.mapping = mapping;
        this.process = process;
        this.expectedGame = expectedGame;
        view = mapping.CreateViewAccessor(0, MapSize, MemoryMappedFileAccess.ReadWrite);
        try { writer = new Mutex(false, WriterName(processId)); }
        catch { view.Dispose(); throw; }
    }

    internal LiveMakeupStatus ReadStatus(ulong now, LiveMakeupStatus previous = null)
    {
        if (process != null && process.HasExited) throw new IOException("原游戏进程已退出。");
        if (view.ReadInt32(0) != Magic || view.ReadInt32(4) != Version || view.ReadInt32(8) != processId)
            throw new IOException("游戏返回的实时换妆接口版本或进程身份不匹配。");
        for (int attempt = 0; attempt < 3; attempt++) {
            ulong heartbeat = view.ReadUInt64(24);
            if (heartbeat == 0 || (heartbeat > now && heartbeat - now > 250))
                throw new IOException("游戏暂未提供实时换妆状态。请切回游戏后再试。");
            ulong age = heartbeat > now ? 0 : now - heartbeat;
            bool fresh = age <= HeartbeatTimeout;
            ulong session = view.ReadUInt64(16);
            ulong target = view.ReadUInt64(32);
            int capability = view.ReadInt32(12);
            bool canRestore = view.ReadInt32(40) == 1;
            int reason = view.ReadInt32(44);
            if (session != view.ReadUInt64(16) || target != view.ReadUInt64(32) || reason != view.ReadInt32(44) ||
                heartbeat != view.ReadUInt64(24) || capability != view.ReadInt32(12)) continue;
            var status = new LiveMakeupStatus(capability, session, target, canRestore, fresh, reason);
            if (!fresh && !Waiting && (previous == null || !previous.Ready || !status.Ready ||
                !status.SameTarget(previous) || age > PauseWindow))
                throw new IOException("游戏状态已过期。可先选妆，请切回游戏操控角色。");
            return status;
        }
        return new LiveMakeupStatus(0, 0, 0, false, false);
    }

    internal void SendLook(LiveMakeupStatus shown, NpcLook look, ulong now, bool stepping = false)
    {
        Send(shown, look.Overlay ? LiveMakeupOperation.Overlay : LiveMakeupOperation.Set,
            (uint)look.Layers.Length, now, look.Payload(), stepping);
    }

    internal void Send(LiveMakeupStatus shown, LiveMakeupOperation operation, uint hash, ulong now, byte[] layers = null, bool stepping = false)
    {
        if (pending != null) throw new IOException("请等待游戏回应上一次试妆请求。");
        if (layers == null ?
            (operation != LiveMakeupOperation.Apply && operation != LiveMakeupOperation.Restore) ||
                (operation == LiveMakeupOperation.Apply) != (hash != 0) :
            (operation != LiveMakeupOperation.Set && operation != LiveMakeupOperation.Overlay) ||
                hash == 0 || hash > 6 || layers.Length != 96)
            throw new ArgumentException("实时妆容请求格式有误。");
        if (process != null) {
            using (GameProcess running = GameProcess.FindUnique(expectedGame, DuplicateGame)) {
                if (running.Id != processId) throw new IOException("原游戏进程已退出，请等游戏重新连接。");
            }
        }
        bool acquired = false;
        try {
            try { acquired = writer.WaitOne(0); }
            catch (AbandonedMutexException) { acquired = true; }
            if (!acquired) throw new IOException("另一个工作台正在等待游戏回应试妆请求。");
            int state = CompareState(Idle, Idle);
            if (state != Idle && state != Completed && state != Canceled)
                throw new IOException("游戏正在处理上一次试妆请求。");
            LiveMakeupStatus status = ReadStatus(now, shown);
            if (shown == null || !shown.Ready || !status.Ready || !status.SameTarget(shown))
                throw new IOException("试妆对象已变化或暂不可用。请确认角色后重试。");
            if (stepping && (shown.QueueOnly || status.QueueOnly))
                throw new IOException("已选中。请点击预览后切回游戏。");
            if (operation == LiveMakeupOperation.Restore && !status.CanRestore)
                throw new IOException("当前妆容没有可用的试妆前状态。");

            var request = new Request(operation, hash, status, now + RequestLifetime, layers);
            view.Write(52, (int)request.Operation);
            view.Write(56, request.Nonce);
            view.Write(64, request.Session);
            view.Write(72, request.Target);
            view.Write(80, request.Deadline);
            view.Write(88, request.Hash);
            view.WriteArray(128, layers ?? new byte[96], 0, 96);
            if (CompareState(Submitted, state) != state) throw new IOException("游戏的换妆通信状态已变化，请重试。");
            pending = request;
        } finally {
            if (acquired && pending == null) writer.ReleaseMutex();
        }
    }

    internal LiveMakeupResult? Poll(ulong now)
    {
        if (pending == null) return null;
        int state = CompareState(Idle, Idle);
        if (state == Submitted && now >= pending.Deadline && CompareState(Canceled, Submitted) == Submitted) {
            Finish();
            return LiveMakeupResult.Expired;
        }
        if (state == Accepted && now >= pending.Deadline + ResponseGracePeriod)
            throw new IOException("游戏未返回本次试妆的确认结果。");
        if (state == Submitted || state == Accepted) return null;
        try {
            if (state != Completed || view.ReadUInt64(96) != pending.Nonce || view.ReadUInt64(104) != pending.Target ||
                view.ReadUInt64(112) != pending.Session || view.ReadUInt32(120) != pending.Hash || view.ReadInt32(124) != (int)pending.Operation)
                throw new IOException("游戏返回的结果与本次试妆请求不匹配，无法确认当前妆容。");
            if (pending.Layers != null)
                for (int i = 0; i < pending.Layers.Length; i++)
                    if (view.ReadByte(224 + i) != pending.Layers[i])
                        throw new IOException("游戏确认的妆层与所选不符，无法确认预览。");
            int code = view.ReadInt32(92);
            if (code < (int)LiveMakeupResult.Applied || code > (int)LiveMakeupResult.MissingDonor ||
                (pending.Operation != LiveMakeupOperation.Restore && code == (int)LiveMakeupResult.Restored) ||
                (pending.Operation == LiveMakeupOperation.Restore && (code == (int)LiveMakeupResult.Applied || code == (int)LiveMakeupResult.AlreadySelected)))
                throw new IOException("游戏返回了未知的试妆结果，无法确认当前妆容。");
            return (LiveMakeupResult)code;
        } finally { Finish(); }
    }

    internal bool CancelBeforeClose()
    {
        if (pending == null) return true;
        int previous = CompareState(Canceled, Submitted);
        if (previous == Accepted) return false;
        Finish();
        return true;
    }

    private void Finish()
    {
        pending = null;
        writer.ReleaseMutex();
    }

    private unsafe int CompareState(int newState, int oldState)
    {
        byte* pointer = null;
        view.SafeMemoryMappedViewHandle.AcquirePointer(ref pointer);
        try { return Interlocked.CompareExchange(ref *(int*)(pointer + view.PointerOffset + StateOffset), newState, oldState); }
        finally { view.SafeMemoryMappedViewHandle.ReleasePointer(); }
    }

    public void Dispose()
    {
        if (pending != null && !CancelBeforeClose()) Finish();
        writer.Dispose();
        view.Dispose();
        mapping.Dispose();
        if (process != null) process.Dispose();
    }

    [DllImport("kernel32.dll")]
    internal static extern ulong GetTickCount64();

    private sealed class Request
    {
        internal readonly LiveMakeupOperation Operation;
        internal readonly uint Hash;
        internal readonly ulong Nonce;
        internal readonly ulong Session;
        internal readonly ulong Target;
        internal readonly ulong Deadline;

        internal readonly byte[] Layers;
        internal Request(LiveMakeupOperation operation, uint hash, LiveMakeupStatus status, ulong deadline, byte[] layers)
        {
            Layers = layers;
            Operation = operation;
            Hash = hash;
            Nonce = BitConverter.ToUInt64(Guid.NewGuid().ToByteArray(), 0);
            Session = status.Session;
            Target = status.Target;
            Deadline = deadline;
        }
    }
}
#endif
