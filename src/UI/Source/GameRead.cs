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

namespace PricillaShape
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
            return @"Local\PricillaShapeV2_" + processId.ToString(CultureInfo.InvariantCulture);
        }

        internal static GameReadRequest Open(string expectedGamePath)
        {
            GameProcess selected = GameProcess.FindUnique(expectedGamePath, "检测到两个同一部署的游戏进程。请只保留需要读取的游戏。");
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
        private const uint QueryLimitedInformation = 0x1000;
        private const uint Synchronize = 0x00100000;
        private const uint WaitObject = 0;
        private const uint WaitTimeout = 258;
        private readonly SafeWaitHandle handle;
        internal readonly int Id;

        private GameProcess(int id, SafeWaitHandle handle)
        {
            Id = id;
            this.handle = handle;
        }

        internal static GameProcess FindUnique(string expectedGamePath, string duplicateMessage)
        {
            GameProcess selected = null;
            bool inaccessible = false;
            Process[] candidates = Process.GetProcessesByName("vodka");
            try
            {
                foreach (Process candidate in candidates)
                {
                    GameProcess inspected = null;
                    try
                    {
                        inspected = Open(candidate.Id);
                        if (!inspected.HasExited && inspected.MatchesPath(expectedGamePath))
                        {
                            if (selected != null) throw new IOException(duplicateMessage);
                            selected = inspected;
                            inspected = null;
                        }
                    }
                    catch (Win32Exception error)
                    {
                        if (error.NativeErrorCode != 87) inaccessible = true;
                    }
                    finally { if (inspected != null) inspected.Dispose(); }
                }
                if (selected == null)
                    throw new IOException(inaccessible ? "找到游戏进程，但无法核对其身份。请确认工具和游戏在同一 Windows 会话中。"
                        : "未找到从当前目录启动的游戏。");
                return selected;
            }
            catch
            {
                if (selected != null) selected.Dispose();
                throw;
            }
            finally
            {
                foreach (Process candidate in candidates) candidate.Dispose();
            }
        }

        internal static GameProcess Open(int processId)
        {
            IntPtr raw = OpenProcess(QueryLimitedInformation | Synchronize, false, processId);
            if (raw == IntPtr.Zero)
                throw new Win32Exception(Marshal.GetLastWin32Error());
            return new GameProcess(processId, new SafeWaitHandle(raw, true));
        }

        internal bool MatchesPath(string expected)
        {
            var path = new StringBuilder(32768);
            int capacity = path.Capacity;
            if (!QueryFullProcessImageName(handle, 0, path, ref capacity))
                throw new Win32Exception(Marshal.GetLastWin32Error());
            return string.Equals(path.ToString(), expected, StringComparison.OrdinalIgnoreCase);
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
                if (status == WaitTimeout) return false;
                throw new Win32Exception(Marshal.GetLastWin32Error());
            }
        }

        public void Dispose() { handle.Dispose(); }

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern IntPtr OpenProcess(uint access, bool inherit, int processId);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        private static extern bool QueryFullProcessImageName(SafeWaitHandle process, int flags, StringBuilder path, ref int size);

        [DllImport("kernel32.dll", SetLastError = true)]
        private static extern uint WaitForSingleObject(SafeWaitHandle handle, uint milliseconds);
    }
}
