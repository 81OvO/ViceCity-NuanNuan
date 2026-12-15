using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.IO.MemoryMappedFiles;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using Microsoft.Win32.SafeHandles;

namespace NuanNuanShape
{
    internal sealed class GameReading
    {
        internal const int Unknown = int.MinValue;
        internal readonly bool LockMuscles;
        internal readonly int Result;
        internal readonly int? RawHeight;
        internal readonly int RoleHandle;
        private readonly int[] weights;

        internal GameReading(int[] fields, int processId)
        {
            if (fields.Length != 23 || fields[0] != GameReadRequest.Magic || fields[1] != 2 || fields[2] != processId ||
                fields[3] < 0 || fields[3] > 3 || (fields[4] != 0 && fields[4] != 1) ||
                (fields[3] == 0 && (fields[22] == 0 || fields[22] == Unknown)))
                throw new IOException("游戏返回的数据与本次读取请求不一致。");

            Result = fields[3];
            LockMuscles = fields[4] != 0;
            RawHeight = Result == 0 && fields[21] != Unknown ? (int?)fields[21] : null;
            RoleHandle = Result == 0 ? fields[22] : 0;
            weights = new int[Setting.All.Length];
            Array.Copy(fields, 5, weights, 0, weights.Length);
        }

        internal int? Get(int index)
        {
            return Result == 0 && weights[index] != Unknown ? (int?)weights[index] : null;
        }

        internal bool IsImportable(int index)
        {
            int? value = Get(index);
            Setting setting = Setting.All[index];
            return value.HasValue && value.Value >= setting.Minimum && value.Value <= setting.Maximum;
        }

        internal ShapeValues Import(ShapeValues draft)
        {
            if (Result != 0)
                throw new InvalidOperationException("游戏还没有提供角色 6 的外观数据。");

            int?[] values = draft.CopyValues();
            for (int index = 0; index < values.Length; index++)
            {
                if (IsImportable(index))
                    values[index] = Get(index);
            }
            return new ShapeValues(LockMuscles, values);
        }

        internal string ResultMessage()
        {
            switch (Result)
            {
                case 1: return "体型已关闭。可在游戏中按 PageUp 开启体型后再读取。";
                case 2: return "角色 6 未就绪。请等角色载入完成后再读取。";
                case 3: return "游戏正在切换配置。请稍等再读取。";
                default: return "已读取游戏。可查看实际值或导入草稿。";
            }
        }
    }

    internal sealed class GameReadRequest : IDisposable
    {
        internal const int Magic = 0x32524350;
        internal const int MapSize = 128;
        private readonly int processId;
        private GameProcess process;
        private readonly MemoryMappedFile mapping;
        private readonly MemoryMappedViewAccessor view;
        private readonly Stopwatch elapsed;
        private readonly int timeoutMilliseconds;

        internal GameReadRequest(int pid, GameProcess process = null, int timeoutMilliseconds = 3000)
        {
            processId = pid;
            this.process = process;
            this.timeoutMilliseconds = timeoutMilliseconds;
            try
            {
                mapping = MemoryMappedFile.CreateNew(MapName(pid), MapSize, MemoryMappedFileAccess.ReadWrite);
                view = mapping.CreateViewAccessor(0, MapSize, MemoryMappedFileAccess.ReadWrite);
                view.Write(0, Magic);
                view.Write(8, processId);
                elapsed = Stopwatch.StartNew();
                SetStatus(1);
            }
            catch (IOException error)
            {
                Dispose();
                throw new IOException("无法创建这次读取请求。可能已有另一次读取正在进行。", error);
            }
            catch
            {
                Dispose();
                throw;
            }
        }

        internal static string MapName(int processId)
        {
            return @"Local\NuanNuanShapeV2_" + processId.ToString(CultureInfo.InvariantCulture);
        }

        internal static GameReadRequest Open(string deploymentRoot)
        {
            GameProcess selected = GameProcess.FindUnique(deploymentRoot);
            return new GameReadRequest(selected.Id, selected);
        }

        internal GameReading Poll()
        {
            try
            {
                if (process != null && process.HasExited)
                    throw new IOException("原游戏进程已退出，本次读取结束。");
            }
            catch (Win32Exception error)
            {
                throw new IOException("无法继续确认原游戏进程的状态。", error);
            }
            if (elapsed.ElapsedMilliseconds >= timeoutMilliseconds)
                throw new IOException("游戏未在约 3 秒内响应。请确认游戏已加载支持读取的角色 6 插件。");
            int state = ReadStatus();
            if (state == 2)
            {
                var response = new int[23];
                if (view.ReadArray(0, response, 0, response.Length) != response.Length)
                    throw new IOException("游戏返回的数据不完整。");
                return new GameReading(response, processId);
            }
            if (state != 1)
                throw new IOException("读取请求的状态异常。");
            return null;
        }

        internal GameProcess TakeProcess()
        {
            GameProcess result = process;
            process = null;
            return result;
        }

        private unsafe void SetStatus(int value)
        {
            byte* pointer = null;
            view.SafeMemoryMappedViewHandle.AcquirePointer(ref pointer);
            try { Interlocked.Exchange(ref *(int*)(pointer + view.PointerOffset + 4), value); }
            finally { view.SafeMemoryMappedViewHandle.ReleasePointer(); }
        }

        private unsafe int ReadStatus()
        {
            byte* pointer = null;
            view.SafeMemoryMappedViewHandle.AcquirePointer(ref pointer);
            try { return Interlocked.CompareExchange(ref *(int*)(pointer + view.PointerOffset + 4), 0, 0); }
            finally { view.SafeMemoryMappedViewHandle.ReleasePointer(); }
        }

        public void Dispose()
        {
            if (view != null) view.Dispose();
            if (mapping != null) mapping.Dispose();
            if (process != null) process.Dispose();
        }
    }

    internal sealed class GameProcess : IDisposable
    {
        private const uint QueryInformation = 0x400, ReadModules = 0x10, Synchronize = 0x00100000;
        private const uint WaitObject = 0, WaitTimeout = 258;
        private const string Unavailable = "未找到当前工作台的有效剧情会话。请确认运行库已加载，且游戏已进入剧情。";
        private readonly SafeWaitHandle handle;
        private MemoryMappedViewAccessor binding;
        private uint[] expected;
        internal readonly int Id;

        private GameProcess(int id, SafeWaitHandle handle)
        {
            Id = id;
            this.handle = handle;
        }

        internal static string SessionName(uint volume, uint high, uint low)
        {
            return String.Format(CultureInfo.InvariantCulture, @"Local\NuanNuanSessionV1_{0:X8}_{1:X8}{2:X8}", volume, high, low);
        }

        private static bool SameRecord(MemoryMappedViewAccessor view, uint[] words)
        {
            if (view.ReadUInt32(32) != 1) return false;
            for (int i = 0; i < words.Length; ++i)
                if (view.ReadUInt32(4L * i) != words[i]) return false;
            return view.ReadUInt32(32) == 1;
        }

        // The DLL is pinned by StudioCore. Match its exact non-main module
        // before connecting to the PID-specific channels. Never query the
        // executable's name, path or version, or enumerate unrelated processes.
        private bool RuntimeLoaded(string path, uint module64k)
        {
            if (!Environment.Is64BitProcess || module64k == 0) return false;
            IntPtr expectedModule = new IntPtr((long)module64k << 16);
            IntPtr[] modules = new IntPtr[1024];
            uint capacity = (uint)(modules.Length * IntPtr.Size), bytes;
            if (!K32EnumProcessModules(handle, modules, capacity, out bytes) || bytes > capacity ||
                bytes % IntPtr.Size != 0 || bytes < 2 * IntPtr.Size || modules[0] == expectedModule ||
                Array.IndexOf(modules, expectedModule, 1, (int)bytes / IntPtr.Size - 1) < 0) return false;
            var found = new StringBuilder(32768);
            uint count = K32GetModuleFileNameExW(handle, expectedModule, found, (uint)found.Capacity);
            return count != 0 && count < found.Capacity &&
                String.Equals(found.ToString(), path, StringComparison.OrdinalIgnoreCase);
        }

        internal static GameProcess FindUnique(string root)
        {
            if (String.IsNullOrWhiteSpace(root)) throw new IOException(Unavailable);
            string mods = Path.GetFullPath(Path.Combine(root, "mods"));
            string path = Path.Combine(mods, "NuanNuanRuntime.dll");
            if (!File.Exists(path) || (File.GetAttributes(mods) & FileAttributes.ReparsePoint) != 0 ||
                (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0) throw new IOException(Unavailable);
            using (var file = File.Open(path, FileMode.Open, FileAccess.Read, FileShare.Read)) {
                uint[] info = new uint[13]; // BY_HANDLE_FILE_INFORMATION
                if (!GetFileInformationByHandle(file.SafeFileHandle, info) || info[10] != 1 ||
                    (info[11] | info[12]) == 0 || (info[0] & 0x410) != 0) throw new IOException(Unavailable);
                string name = SessionName(info[7], info[11], info[12]);
                MemoryMappedViewAccessor view = null;
                GameProcess process = null;
                try {
                    using (var map = MemoryMappedFile.OpenExisting(name, MemoryMappedFileRights.Read))
                        view = map.CreateViewAccessor(0, 40, MemoryMappedFileAccess.Read);
                    var words = new uint[10];
                    if (view.ReadArray(0, words, 0, words.Length) != words.Length ||
                        words[0] != 0x31534e4e || words[1] != 1 || words[2] == 0 || words[2] > Int32.MaxValue ||
                        words[5] != info[7] || words[6] != info[11] || words[7] != info[12] ||
                        words[8] != 1 || words[9] == 0) throw new IOException(Unavailable);
                    uint session, own;
                    if (!ProcessIdToSessionId((int)words[2], out session) ||
                        !ProcessIdToSessionId(GetCurrentProcessId(), out own) || own != session) throw new IOException(Unavailable);
                    process = Open((int)words[2]);
                    if (process.CreationFileTime != (words[3] | ((ulong)words[4] << 32)) ||
                        !process.RuntimeLoaded(path, words[9]) || process.HasExited || !SameRecord(view, words))
                        throw new IOException(Unavailable);
                    process.binding = view;
                    process.expected = words;
                    view = null;
                    GameProcess verified = process;
                    process = null;
                    return verified;
                } catch (FileNotFoundException error) {
                    throw new IOException(Unavailable, error);
                } finally {
                    if (view != null) view.Dispose();
                    if (process != null) process.Dispose();
                }
            }
        }

        private static GameProcess Open(int processId)
        {
            IntPtr raw = OpenProcess(QueryInformation | ReadModules | Synchronize, false, processId);
            if (raw == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error());
            return new GameProcess(processId, new SafeWaitHandle(raw, true));
        }

        internal ulong CreationFileTime
        {
            get
            {
                ulong created, exited, kernel, user;
                if (!GetProcessTimes(handle, out created, out exited, out kernel, out user))
                    throw new Win32Exception(Marshal.GetLastWin32Error());
                return created;
            }
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern bool GetProcessTimes(SafeWaitHandle process, out ulong created, out ulong exited,
            out ulong kernel, out ulong user);

        internal bool HasExited
        {
            get
            {
                uint status = WaitForSingleObject(handle, 0);
                if (status == WaitObject) return true;
                if (status == WaitTimeout) return binding != null && !SameRecord(binding, expected);
                throw new Win32Exception(Marshal.GetLastWin32Error());
            }
        }

        public void Dispose()
        {
            if (binding != null) binding.Dispose();
            handle.Dispose();
        }

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr OpenProcess(uint access, bool inherit, int processId);

        [DllImport("kernel32.dll")]
        private static extern bool GetFileInformationByHandle(SafeFileHandle file, [Out] uint[] info);
        [DllImport("kernel32.dll")]
        private static extern bool K32EnumProcessModules(SafeWaitHandle process, [Out] IntPtr[] modules, uint capacity, out uint bytes);
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, ExactSpelling = true)]
        private static extern uint K32GetModuleFileNameExW(SafeWaitHandle process, IntPtr module, StringBuilder path, uint size);
        [DllImport("kernel32.dll")]
        private static extern bool ProcessIdToSessionId(int pid, out uint session);
        [DllImport("kernel32.dll")]
        private static extern int GetCurrentProcessId();

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern uint WaitForSingleObject(SafeWaitHandle handle, uint milliseconds);
    }
}
